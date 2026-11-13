#pragma once

#include <cstdio>
#include <cstdarg>
#include <vector>

#include <Windows.h>

struct Color
{
	uint8_t r;
	uint8_t g;
	uint8_t b;
	uint8_t a;
};

template<typename T, std::size_t Align>
struct AlignedAllocator
{
	using value_type = T;

	AlignedAllocator() noexcept = default;

	template<typename U>
	AlignedAllocator(const AlignedAllocator<U, Align>&) noexcept {}

	T* allocate(std::size_t n)
	{
		if (n == 0)
		{
			return nullptr;
		}

		if (n > std::numeric_limits<std::size_t>::max() / sizeof(T))
		{
			throw std::bad_array_new_length();
		}

		return static_cast<T*>(::operator new(n * sizeof(T), std::align_val_t{ Align }));
	}

	void deallocate(T* p, [[maybe_unused]] std::size_t n) noexcept
	{
		::operator delete(p, std::align_val_t{ Align });
	}

	template<typename U>
	struct rebind { using other = AlignedAllocator<U, Align>; };
};

template<typename T, typename U, std::size_t A>
bool operator==([[maybe_unused]] const AlignedAllocator<T, A>& lhs, 
	[[maybe_unused]] const AlignedAllocator<U, A>& rhs) noexcept
{
	return true;
}

class Framebuffer
{
public:
	Framebuffer() :
		m_width(0), m_height(0), m_stride(0) { }

	int Width() const { return m_width; }
	int Height() const { return m_height; }
	int Stride() const { return m_stride; }
	Color* Data() { return m_buffer.data(); }
	const Color* Data() const { return m_buffer.data(); }

	void Resize(int w, int h)
	{
		m_width = w;
		m_height = h;
		m_stride = (w + 15) & ~15;
		m_buffer.resize(m_stride * m_height);
	}

	void Clear()
	{
		std::fill(m_buffer.begin(), m_buffer.end(), Color{});
	}

	Color& operator()(int r, int c)
	{
		return m_buffer[r * m_stride + c];
	}

	const Color& operator()(int r, int c) const
	{
		return m_buffer[r * m_stride + c];
	}

private:
	std::vector<Color, AlignedAllocator<Color, 64>> m_buffer;
	int m_width;
	int m_height;
	int m_stride;
};

inline void DbgPrint(const wchar_t* fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	wchar_t buf[512];
	vswprintf_s(buf, fmt, args);
	OutputDebugStringW(buf);
}

inline void DbgPrint(const char* fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	char buf[512];
	vsprintf_s(buf, fmt, args);
	OutputDebugStringA(buf);
}

inline void DbgPrint(const wchar_t* fmt)
{
	OutputDebugStringW(fmt);
}

inline void DbgPrint(const char* fmt)
{
	OutputDebugStringA(fmt);
}

#ifdef _DEBUG
#define DBG_PRINT DbgPrint
#else
#define DBG_PRINT
#endif
