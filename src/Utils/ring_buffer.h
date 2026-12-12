#pragma once

#include <array>

#include <array>
#include <cassert>

// Fixed-capacity ring buffer: once full, push() overwrites the oldest element.
// at(0) is the oldest element, at(size() - 1) the newest.
template <typename T, int Capacity>
class RingBuffer
{
	static_assert(Capacity > 0, "RingBuffer needs a positive capacity");

public:
	static constexpr int capacity = Capacity;

	void clear() { head_ = 0; count_ = 0; }
	int  size()  const { return count_; }
	bool empty() const { return count_ == 0; }

	const T& at(const int k) const
	{
		assert(k >= 0 && k < count_);
		return buf_[(head_ + k) % Capacity];
	}
	const T& newest() const
	{
		assert(count_ > 0);
		return at(count_ - 1);
	}

	void push(const T& value)
	{
		if (count_ < Capacity)
			buf_[(head_ + count_++) % Capacity] = value;
		else
		{
			buf_[head_] = value;
			head_ = (head_ + 1) % Capacity;
		}
	}

private:
	std::array<T, Capacity> buf_{};
	int head_ = 0;   // index of the oldest element
	int count_ = 0;
};
