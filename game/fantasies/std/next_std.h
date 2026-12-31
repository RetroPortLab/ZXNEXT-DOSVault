// NEXTDOSVAULT: the few things the pinball engine takes from the C++ library,
// which the Next's compiler comes without.  Only what is used, and simply made:
// memory comes from a store that is emptied when a table is left (next_main.cpp),
// so nothing here is given back one by one.
// GPL-3.0 or later
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

void *next_alloc(size_t bytes);         // zeros; ends the game if there is no room
[[noreturn]] void next_fail(const char *why);
inline void *operator new(size_t, void *p) noexcept { return p; }

namespace std {
using ::size_t; using ::ptrdiff_t;
using ::int8_t; using ::int16_t; using ::int32_t; using ::int64_t;
using ::uint8_t; using ::uint16_t; using ::uint32_t; using ::uint64_t;
using nullptr_t = decltype(nullptr);

template <class T> struct remove_reference { using type = T; };
template <class T> struct remove_reference<T &> { using type = T; };
template <class T> struct remove_reference<T &&> { using type = T; };
template <class T> using remove_ref = typename remove_reference<T>::type;
template <class T> constexpr remove_ref<T> &&move(T &&v) noexcept { return static_cast<remove_ref<T> &&>(v); }
template <class T> constexpr T &&forward(remove_ref<T> &v) noexcept { return static_cast<T &&>(v); }
template <class T, class U = T> constexpr T exchange(T &v, U &&n) { T was = std::move(v); v = std::forward<U>(n); return was; }
template <class T> constexpr void swap(T &a, T &b) { T t = std::move(a); a = std::move(b); b = std::move(t); }
template <class A, class B> struct pair { A first; B second; };
template <class A, class B> pair(A, B) -> pair<A, B>;

template <class T> constexpr const T &min(const T &a, const T &b) { return b < a ? b : a; }
template <class T> constexpr const T &max(const T &a, const T &b) { return a < b ? b : a; }
template <class T> constexpr const T &clamp(const T &v, const T &lo, const T &hi) { return v < lo ? lo : hi < v ? hi : v; }
template <class I, class T> void fill(I a, I b, const T &v) { for (; a != b; ++a) *a = v; }
template <class I, class N, class O> O copy_n(I from, N n, O to) { for (; n > 0; --n) *to++ = *from++; return to; }
template <class T, size_t N> constexpr size_t size(const T (&)[N]) { return N; }

template <class T> class initializer_list {     // (the compiler makes these: its fields in this order)
	const T *p_; size_t n_;
	constexpr initializer_list(const T *p, size_t n) : p_(p), n_(n) {}
public:
	constexpr initializer_list() : p_(nullptr), n_(0) {}
	constexpr size_t size() const { return n_; }
	constexpr const T *begin() const { return p_; }
	constexpr const T *end() const { return p_ + n_; }
};

template <class T, size_t N> struct array {
	T v[N];
	constexpr T &operator[](size_t i) { return v[i]; }
	constexpr const T &operator[](size_t i) const { return v[i]; }
	constexpr size_t size() const { return N; }
	constexpr T *begin() { return v; }
	constexpr T *end() { return v + N; }
	constexpr const T *begin() const { return v; }
	constexpr const T *end() const { return v + N; }
	constexpr T *data() { return v; }
	constexpr const T *data() const { return v; }
	void fill(const T &x) { for (T &a : v) a = x; }
};
template <class T, class... U> array(T, U...) -> array<T, 1 + sizeof...(U)>;

template <class T> class vector {
	T *p_ = nullptr; size_t n_ = 0, room_ = 0;
	void grow(size_t n)
	{
		if (n <= room_) return;
		T *q = static_cast<T *>(next_alloc(n * sizeof(T)));
		for (size_t i = 0; i < n_; i++) new (q + i) T(std::move(p_[i]));
		p_ = q; room_ = n;
	}
public:
	vector() = default;
	vector(size_t n, const T &v) { assign(n, v); }
	vector(const vector &) = delete;
	vector &operator=(const vector &) = delete;
	vector(vector &&o) : p_(o.p_), n_(o.n_), room_(o.room_) { o.p_ = nullptr; o.n_ = o.room_ = 0; }
	vector &operator=(vector &&o) { p_ = o.p_; n_ = o.n_; room_ = o.room_; o.p_ = nullptr; o.n_ = o.room_ = 0; return *this; }
	// a place in memory that is already there (the program as it was read)
	void adopt(T *p, size_t n) { p_ = p; n_ = room_ = n; }
	void assign(size_t n, const T &v) { n_ = 0; grow(n); n_ = n; for (size_t i = 0; i < n; i++) new (p_ + i) T(v); }
	void resize(size_t n, const T &v = T()) { grow(n); for (size_t i = n_; i < n; i++) new (p_ + i) T(v); n_ = n; }
	void push_back(T v) { if (n_ == room_) grow(room_ ? room_ * 2 : 8); new (p_ + n_++) T(std::move(v)); }
	void clear() { n_ = 0; }
	size_t size() const { return n_; }
	bool empty() const { return !n_; }
	T &operator[](size_t i) { return p_[i]; }
	const T &operator[](size_t i) const { return p_[i]; }
	T *data() { return p_; }
	const T *data() const { return p_; }
	T *begin() { return p_; }
	T *end() { return p_ + n_; }
	const T *begin() const { return p_; }
	const T *end() const { return p_ + n_; }
};

inline constexpr size_t dynamic_extent = static_cast<size_t>(-1);
template <class T> class span {
	T *p_ = nullptr; size_t n_ = 0;
public:
	constexpr span() = default;
	constexpr span(T *p, size_t n) : p_(p), n_(n) {}
	template <class C> constexpr span(const C &c) : p_(c.data()), n_(c.size()) {}
	constexpr T &operator[](size_t i) const { return p_[i]; }
	constexpr size_t size() const { return n_; }
	constexpr bool empty() const { return !n_; }
	constexpr T *data() const { return p_; }
	constexpr T *begin() const { return p_; }
	constexpr T *end() const { return p_ + n_; }
	constexpr span subspan(size_t at, size_t n = dynamic_extent) const { return {p_ + at, n == dynamic_extent ? n_ - at : n}; }
};

class string_view {
	const char *p_ = ""; size_t n_ = 0;
public:
	constexpr string_view() = default;
	constexpr string_view(const char *s) : p_(s) { while (s[n_]) n_++; }
	constexpr size_t size() const { return n_; }
	constexpr bool empty() const { return !n_; }
	constexpr char operator[](size_t i) const { return p_[i]; }
	constexpr string_view substr(size_t at, size_t n = static_cast<size_t>(-1)) const { string_view v; v.p_ = p_ + (at < n_ ? at : n_); v.n_ = at < n_ ? n_ - at : 0; if (v.n_ > n) v.n_ = n; return v; }
	constexpr const char *data() const { return p_; }
	constexpr const char *begin() const { return p_; }
	constexpr const char *end() const { return p_ + n_; }
};

struct nullopt_t {}; inline constexpr nullopt_t nullopt{};
template <class T> class optional {
	T v_{}; bool on_ = false;
public:
	optional() = default;
	optional(nullopt_t) {}
	optional(const T &v) : v_(v), on_(true) {}
	optional &operator=(const T &v) { v_ = v; on_ = true; return *this; }
	template <class... A> void emplace(A &&...a) { v_ = T(std::forward<A>(a)...); on_ = true; }
	void reset() { on_ = false; }
	bool has_value() const { return on_; }
	explicit operator bool() const { return on_; }
	T &operator*() { return v_; }
	const T &operator*() const { return v_; }
};

template <class F> class function;
template <class R, class... A> class function<R(A...)> {
	R (*call_)(void *, A...) = nullptr;
	void *what_ = nullptr;
	uint32_t small_[2];             // (what most of the engine's take: no memory of their own)
	bool in_ = false;
	template <class F> static R run(void *f, A... a) { return (*static_cast<F *>(f))(std::forward<A>(a)...); }
	void take(const function &o) { call_ = o.call_; what_ = o.what_; in_ = o.in_; small_[0] = o.small_[0]; small_[1] = o.small_[1]; }
public:
	function() = default;
	function(nullptr_t) {}
	function(const function &o) { take(o); }
	function(function &o) { take(o); }
	function(function &&o) { take(o); }
	function &operator=(const function &o) { take(o); return *this; }
	function &operator=(function &&o) { take(o); return *this; }
	template <class F> function(F f)
	{
		call_ = run<F>;
		if constexpr (sizeof(F) <= sizeof small_ && __is_trivially_copyable(F)) { new (small_) F(f); in_ = true; }
		else what_ = new (next_alloc(sizeof(F))) F(std::move(f));
	}
	explicit operator bool() const { return call_ != nullptr; }
	R operator()(A... a) const { return call_(in_ ? const_cast<uint32_t *>(small_) : what_, std::forward<A>(a)...); }
};

template <class T> class unique_ptr {
	T *p_ = nullptr;
public:
	unique_ptr() = default;
	unique_ptr(nullptr_t) {}
	explicit unique_ptr(T *p) : p_(p) {}
	template <class U> unique_ptr(unique_ptr<U> &&o) : p_(o.release()) {}
	unique_ptr(unique_ptr &&o) : p_(o.release()) {}
	unique_ptr &operator=(unique_ptr &&o) { p_ = o.release(); return *this; }
	T *release() { T *p = p_; p_ = nullptr; return p; }
	T *get() const { return p_; }
	T *operator->() const { return p_; }
	T &operator*() const { return *p_; }
	explicit operator bool() const { return p_ != nullptr; }
};
template <class T, class... A> unique_ptr<T> make_unique(A &&...a) { return unique_ptr<T>(new (next_alloc(sizeof(T))) T(std::forward<A>(a)...)); }

// The music is played by the sound's interrupt and the table by the game: one
// processor, so what must not be cut in two is done with the interrupts held.
enum memory_order { memory_order_relaxed, memory_order_acquire, memory_order_release };
template <class T> class atomic {
	volatile T v_;
public:
	atomic(T v) : v_(v) {}
	T load(memory_order = memory_order_acquire) const { return v_; }
	void store(T v, memory_order = memory_order_release) { v_ = v; }
	bool compare_exchange_weak(T &was, T v, memory_order, memory_order)
	{
		uint32_t s;
		__asm__ volatile("csrrci %0, mstatus, 8" : "=r"(s) :: "memory");
		const T now = v_;
		const bool same = now == was;
		if (same) v_ = v; else was = now;
		__asm__ volatile("csrs mstatus, %0" :: "r"(s & 8) : "memory");
		return same;
	}
};

// a generator for the game's chances (not the library's own numbers: nothing
// here is to be played again from a recording)
class mt19937_64 {
	uint64_t s_;
public:
	explicit mt19937_64(uint64_t seed = 1) : s_(seed * 0x9E3779B97F4A7C15ull + 0x1234567) {}
	uint32_t operator()()
	{
		s_ ^= s_ << 13; s_ ^= s_ >> 7; s_ ^= s_ << 17;
		return static_cast<uint32_t>(s_ >> 32);
	}
};
}  // namespace std
