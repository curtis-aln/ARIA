#pragma once
#include <cstddef>
#include <iterator>
#include <vector>

namespace ovec_debug
{
	// Fixed-capacity history: once full, the oldest entry is overwritten. Indexing is oldest-first.
	template <class T>
	class RingBuffer
	{
	public:
		class const_iterator
		{
		public:
			using iterator_category = std::forward_iterator_tag;
			using value_type = T;
			using difference_type = std::ptrdiff_t;
			using pointer = const T*;
			using reference = const T&;
			const_iterator(const RingBuffer* rb, size_t i) : rb_(rb), i_(i) {}
			reference operator*() const { return (*rb_)[i_]; }
			pointer operator->() const { return &(*rb_)[i_]; }
			const_iterator& operator++() { ++i_; return *this; }
			const_iterator operator++(int) { auto t = *this; ++i_; return t; }
			bool operator==(const const_iterator& o) const { return i_ == o.i_; }
			bool operator!=(const const_iterator& o) const { return i_ != o.i_; }
		private:
			const RingBuffer* rb_; size_t i_;
		};

		explicit RingBuffer(size_t capacity = 4096) : cap_(capacity) {}

		void push(const T& v)
		{
			if (cap_ == 0) return;
			if (buf_.size() < cap_) buf_.push_back(v);
			else { buf_[head_] = v; head_ = (head_ + 1) % cap_; }
		}
		void push_back(const T& v) { push(v); }   // vector-compatible name
		void clear() { buf_.clear(); head_ = 0; }
		void reserve(size_t n) { buf_.reserve(n < cap_ ? n : cap_); }

		void set_capacity(size_t cap)             // keeps the newest `cap` entries
		{
			std::vector<T> keep;
			for (size_t i = size() > cap ? size() - cap : 0; i < size(); ++i) keep.push_back((*this)[i]);
			buf_ = std::move(keep); head_ = 0; cap_ = cap;
			if (buf_.size() > cap_) buf_.resize(cap_);
		}

		size_t size() const { return buf_.size(); }
		size_t capacity() const { return cap_; }
		bool   empty() const { return buf_.empty(); }
		const T& operator[](size_t i) const { return buf_[(head_ + i) % buf_.size()]; }
		const T& front() const { return (*this)[0]; }
		const T& back() const { return (*this)[size() - 1]; }
		const_iterator begin() const { return { this, 0 }; }
		const_iterator end() const { return { this, size() }; }

	private:
		std::vector<T> buf_;
		size_t head_ = 0;   // oldest entry once full; 0 until then
		size_t cap_;
	};
}