#pragma once
/*
 * JThread.hpp - portable std::jthread / std::stop_token facade (vc::JThread,
 * vc::StopToken): aliases where C++20 thread support is complete, otherwise a
 * std::thread + atomic stop flag fallback.
 *
 * Measured 2026-11-10 (AppleClang 16 / libc++ 180100): __cpp_lib_jthread is NOT
 * defined. libc++ ships <jthread> but gates it behind
 * _LIBCPP_HAS_NO_EXPERIMENTAL_STOP_TOKEN (requiring _LIBCPP_ENABLE_EXPERIMENTAL
 * and a rebuilt libc++), so the fallback below is what compiles here and 8 TUs use
 * it. Always use vc::JThread, never std::jthread.
 *
 * Covered: construction from any callable (optionally taking a stop token first,
 * as std::jthread), request_stop()/join()/joinable(), and RAII destruction that
 * requests stop and joins. Unused here: stop_callback, get_stop_source(),
 * handle(), native_handle(), stop_possible().
 */

#include <atomic>
#include <concepts>
#include <memory>
#include <mutex>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>

#if defined(__cpp_lib_jthread)

#include <thread>

namespace vc {

using JThread = std::jthread;
using StopToken = std::stop_token;

} // namespace vc

#else

namespace vc {

class StopToken {
public:
	StopToken() = default;

	[[nodiscard]] bool stop_requested() const noexcept {
		return state_ && state_->load(std::memory_order_relaxed);
	}

private:
	friend class JThread;
	explicit StopToken(std::shared_ptr<std::atomic_bool> state)
			: state_(std::move(state)) {}

	std::shared_ptr<std::atomic_bool> state_;
};

class JThread {
public:
	JThread() = default;

	template <typename F, typename... Args>
		requires std::invocable<std::decay_t<F>, StopToken, std::decay_t<Args>...> ||
		         std::invocable<std::decay_t<F>, std::decay_t<Args>...>
	explicit JThread(F&& f, Args&&... args) {
		using DecayedF = std::decay_t<F>;

		if constexpr (std::invocable<DecayedF, StopToken, std::decay_t<Args>...>) {
			stopFlag_ = std::make_shared<std::atomic_bool>(false);
			StopToken token{stopFlag_};
			thread_ = std::thread(
					[f = DecayedF(std::forward<F>(f)),
			         tup = std::make_tuple(std::forward<Args>(args)...),
			         token = std::move(token)]() mutable {
						std::apply(
								[&f, &token](auto&&... unpacked) {
									std::invoke(std::move(f), token,
									            std::move(unpacked)...);
								},
								std::move(tup));
					});
		} else {
			thread_ = std::thread(DecayedF(std::forward<F>(f)),
			                      std::forward<Args>(args)...);
		}
	}

	~JThread() {
		if (joinable()) {
			request_stop();
			join();
		}
	}

	JThread(const JThread&) = delete;
	JThread& operator=(const JThread&) = delete;

	JThread(JThread&&) noexcept = default;
	// Like std::jthread, assignment stops and joins a running task first. Nothing
	// here move-assigns; keep it simple and correct.
	JThread& operator=(JThread&& other) noexcept {
		if (this != &other) {
			if (joinable()) {
				request_stop();
				join();
			}
			thread_ = std::move(other.thread_);
			stopFlag_ = std::move(other.stopFlag_);
		}
		return *this;
	}

	[[nodiscard]] bool joinable() const noexcept {
		return thread_.joinable();
	}

	void join() {
		if (joinable())
			thread_.join();
	}

	void request_stop() noexcept {
		if (stopFlag_)
			stopFlag_->store(true, std::memory_order_relaxed);
	}

private:
	std::thread thread_;
	std::shared_ptr<std::atomic_bool> stopFlag_;
};

} // namespace vc

#endif // __cpp_lib_jthread
