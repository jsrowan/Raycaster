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

	Color& operator()(int r, int c)
	{
		return m_buffer[r * m_stride + c];
	}

	const Color& operator()(int r, int c) const
	{
		return m_buffer[r * m_stride + c];
	}

private:
	std::vector<Color> m_buffer;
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
