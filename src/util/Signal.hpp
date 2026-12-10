#pragma once
// Signal.hpp - Lightweight signals for non-Qt classes
// Because sometimes you don't want QObject overhead

#include <algorithm>
#include <functional>
#include <mutex>
#include <type_traits>
#include <utility>
#include <vector>

namespace vc {

template <typename... Args>
class Signal {
    /// Lifetime: a Signal knows nothing about its subscribers. `Slot` is a plain
    /// `std::function`, so a subscriber that captures `this` and dies leaves a
    /// callable into freed memory. Retain the `SlotId` from `connect` and
    /// `disconnect` it before the subscriber dies (Qt's context object does this
    /// automatically; this does not).
    ///
    /// Concurrency: every member is mutex-protected, so `connect`/`disconnect` may
    /// race an emit. An emit snapshots the active slots under the mutex, and a
    /// `disconnect` during it only marks the connection inactive and defers the
    /// sweep (`emitDepth_`), so the snapshot stays valid. It does not exclude a
    /// slot already running: destruction must not race the last emit into one.

public:
    using Slot = std::function<void(Args...)>;
    using SlotId = std::size_t;

    // Fan-out is a compile-time property of the signal, not a per-emit runtime
    // branch. `Slot`'s invoker takes every argument by value, so a payload that
    // cannot be copied cannot be delivered to two subscribers: the second one
    // would receive the same xvalue the first already moved out of. Saying so
    // here is a compile error at the declaration, whereas checking it in
    // `emitSignal` would be an assert that compiles out under NDEBUG -- and
    // the distributable builds are Release, so that check would leave a
    // release-only silent-corruption path. References are judged on the
    // pointee, so `Signal<const std::vector<SunoClip>&>` is judged on the
    // vector.
    static_assert((std::is_copy_constructible_v<std::remove_cvref_t<Args>> && ... && true),
                  "Signal payload must be copy-constructible: every subscriber but the "
                  "last receives a copy, and a runtime check for that would compile out "
                  "of Release builds");

private:
    struct Connection {
        SlotId id;
        Slot callback;
        bool active{true};
    };

    std::vector<Connection> slots_;
    SlotId nextId_{0};
    mutable std::mutex mutex_;
    /// Depth of the current emit chain. A slot may emit this same signal, so
    /// `emitSignal` is re-entrant and only the outermost emit may touch `slots_`.
    /// A bool was wrong: an inner `false` ran the sweep early and sent the outer
    /// emit's remaining `disconnect` calls into `erase_if` on the live list.
    std::size_t emitDepth_{0};
    /// Set only when a mark changed a connection, so the common no-disconnect
    /// emit skips the sweep. Cleared by that sweep and nowhere else.
    bool cleanupPending_{false};

    /// Leaves the emit chain; only the emit whose decrement lands on zero sweeps.
    /// A subscriber can throw, so this runs from `EmitGuard`'s destructor, the one
    /// thing guaranteed to run. A depth stranded above zero would disable the
    /// deferred cleanup for good: dead connections called forever, never swept.
    /// `noexcept` holds: the mutex is never held across a slot invocation, and
    /// `std::erase_if` on a vector of `std::function` cannot throw.
    void leaveEmit() noexcept {
        std::lock_guard lock(mutex_);
        if (--emitDepth_ > 0) {
            // An outer emit is still iterating its own snapshot; it owns the
            // sweep, and the flag stays set for it.
            return;
        }
        if (cleanupPending_) {
            // Cleanup inactive connections
            std::erase_if(slots_, [](const Connection& c) { return !c.active; });
            cleanupPending_ = false;
        }
    }

    /// RAII owner of one emit level. The decrement lives in the destructor because
    /// a throwing subscriber runs no code after it.
    class EmitGuard {
    public:
        explicit EmitGuard(Signal& owner) noexcept : owner_(&owner) {}
        ~EmitGuard() { owner_->leaveEmit(); }

        EmitGuard(const EmitGuard&) = delete;
        EmitGuard& operator=(const EmitGuard&) = delete;
        EmitGuard(EmitGuard&&) = delete;
        EmitGuard& operator=(EmitGuard&&) = delete;

    private:
        Signal* owner_;
    };

public:
    Signal() = default;
    ~Signal() = default;

    // Non-copyable, moveable
    Signal(const Signal&) = delete;
    Signal& operator=(const Signal&) = delete;
    Signal(Signal&&) noexcept = default;
    Signal& operator=(Signal&&) noexcept = default;

    // Connect a callback, returns ID for disconnection
    SlotId connect(Slot callback) {
        std::lock_guard lock(mutex_);
        SlotId id = nextId_++;
        slots_.push_back({id, std::move(callback), true});
        return id;
    }

    // Disconnect by ID
    void disconnect(SlotId id) {
        std::lock_guard lock(mutex_);
        if (emitDepth_ == 0) {
            std::erase_if(slots_, [id](const Connection& c) { return c.id == id; });
        } else {
            // Mark inactive, clean up later. The flag records that something
            // changed, so an emit with nothing to sweep skips it.
            for (auto& conn : slots_) {
                if (conn.id == id && conn.active) {
                    conn.active = false;
                    cleanupPending_ = true;
                }
            }
        }
    }

    // Disconnect all
    void disconnectAll() {
        std::lock_guard lock(mutex_);
        if (emitDepth_ == 0) {
            slots_.clear();
        } else {
            for (auto& conn : slots_) {
                if (conn.active) {
                    conn.active = false;
                    cleanupPending_ = true;
                }
            }
        }
    }

    // Emit to all connected slots.
    //
    // Perfect forwarding is deliberate: the old by-value parameter copied the
    // payload once per subscriber, ~8 MB per frame on `frameCaptured` right after
    // the GPU readback.
    // `Ts&&...` is deduced so it is a real forwarding reference. `Args&&` would be
    // pinned by the class parameters and reject every non-const lvalue caller; the
    // static_assert below restores the type check deduction gives up.
    // A move is destructive, so the *last* active subscriber takes the forwarded
    // value and earlier ones copy the still-intact payload. `frameCaptured` has
    // one production subscriber (VisualizerWindow.cpp:83), so the hot path pays
    // zero copies. Measured copies, old -> new: 1 sub rvalue 1->0, 1 sub lvalue
    // 2->1, 2 subs lvalue 3->2, 3 subs rvalue 3->2; moves unchanged.
    template <typename... Ts>
    void emitSignal(Ts&&... args) {
        // Constrain here: deduction no longer does, and a wrong-typed call would
        // otherwise fail inside std::function's invoker, naming the lambda's
        // parameter instead of the payload.
        static_assert(sizeof...(Ts) == sizeof...(Args) &&
                              (std::is_convertible_v<Ts, Args> && ... && true),
                      "emitSignal arguments must match the signal's declared payload");

        std::vector<Slot> slotsToCall;
        {
            std::lock_guard lock(mutex_);
            slotsToCall.reserve(slots_.size());
            for (const auto& conn : slots_) {
                if (conn.active) {
                    slotsToCall.push_back(conn.callback);
                }
            }
            // Entered last inside the same critical section: nothing between this
            // increment and the guard can throw, so the guard owns the decrement.
            ++emitDepth_;
        }
        const EmitGuard guard{*this};

        for (std::size_t i = 0, n = slotsToCall.size(); i < n; ++i) {
            if (i + 1 == n) {
                slotsToCall[i](std::forward<Ts>(args)...);
            } else {
                slotsToCall[i](args...);
            }
        }
    }

    // Operator() shorthand
    template <typename... Ts>
    void operator()(Ts&&... args) {
        emitSignal(std::forward<Ts>(args)...);
    }

    // Check if any slots connected
    [[nodiscard]] bool hasConnections() const {
        std::lock_guard lock(mutex_);
        return !slots_.empty();
    }

    [[nodiscard]] std::size_t connectionCount() const {
        std::lock_guard lock(mutex_);
        return slots_.size();
    }
};

} // namespace vc