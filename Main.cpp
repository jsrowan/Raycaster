#include <stdexcept>
#include <memory>
#include <optional>

#include <Windows.h>
#include <objbase.h>
#include <d3d11_1.h>
#include <dxgi1_6.h>
#include <wil/com.h>
#include <immintrin.h>

#include "Device.h"
#include "Game.h"

#define DBG_PRNT

using wil::com_ptr;

namespace
{
	constexpr const wchar_t* WINDOW_CLASS_NAME = L"RaycasterWindowClass";
	constexpr int DEFAULT_WIDTH = 640;
	constexpr int DEFAULT_HEIGHT = 480;
	constexpr UINT WM_TOGGLEFULLSCREEN = WM_USER;
	constexpr double SMOOTHING = 0.95;
	
	void ValidateWindowPlacement(WINDOWPLACEMENT& wp)
	{
		// Ensure we don't restore to a minimized state
		if ((wp.showCmd == SW_SHOWMINIMIZED) || (wp.showCmd == SW_HIDE))
		{
			wp.showCmd = SW_SHOWNORMAL;
		}
		// Validate that the existing window placement is not off-screen
		HMONITOR hMon = MonitorFromRect(&wp.rcNormalPosition, MONITOR_DEFAULTTONULL);
		if (!hMon)
		{
			wp.rcNormalPosition = { 50, 50, 50 + DEFAULT_WIDTH, 50 + DEFAULT_HEIGHT };
		}
	}

	// Window state to be maintained across multiple calls to WndProc
	struct WindowState
	{
		bool minimized;
		bool sizemove;
		bool suspended;
		bool fullscreen;
		bool focused;
		bool active;
		WINDOWPLACEMENT wp;

		WindowState() :
			minimized(false), sizemove(false), suspended(false), fullscreen(false), focused(true), 
			active(true), wp{ sizeof(WINDOWPLACEMENT) } { }
	};

	// Frame events to be handled in the game loop
	struct FrameEvents
	{
		bool windowResized;
		bool paused;
		bool resumed;
		int newWidth;
		int newHeight;

		FrameEvents() :
			windowResized(false), paused(false), resumed(false), newWidth(0), newHeight(0) { }
	};

	FrameEvents g_frameEvents;
	
	LRESULT WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
	{
		static WindowState s_state;

		switch (uMsg)
		{
		case WM_GETMINMAXINFO:
		{
			if (lParam)
			{
				auto info = reinterpret_cast<MINMAXINFO*>(lParam);
				info->ptMinTrackSize.x = 320;
				info->ptMinTrackSize.y = 200;
			}
			return 0;
		}
		case WM_DESTROY:
		{
			PostQuitMessage(0);
			return 0;
		}
		case WM_PAINT:
		{
			PAINTSTRUCT ps{};
			BeginPaint(hWnd, &ps);
			EndPaint(hWnd, &ps);
			return 0;
		}
		case WM_SIZE:
		{
			s_state.minimized = wParam == SIZE_MINIMIZED;
			if (!s_state.minimized && !s_state.sizemove)
			{
				int newWidth = LOWORD(lParam);
				int newHeight = HIWORD(lParam);
				g_frameEvents.windowResized = true;
				g_frameEvents.newWidth = newWidth;
				g_frameEvents.newHeight = newHeight;
			}
			break;
		}
		case WM_ENTERSIZEMOVE:
		{
			s_state.sizemove = true;
			break;
		}
		case WM_EXITSIZEMOVE:
		{
			s_state.sizemove = false;
			// Another WM_SIZE may not be sent, so we need to find the new window size here
			RECT rc;
			GetClientRect(hWnd, &rc);
			int newWidth = rc.right - rc.left;
			int newHeight = rc.bottom - rc.top;
			g_frameEvents.windowResized = true;
			g_frameEvents.newWidth = newWidth;
			g_frameEvents.newHeight = newHeight;
			break;
		}
		case WM_ACTIVATEAPP:
		{
			s_state.focused = wParam == TRUE;
			break;
		}
		case WM_POWERBROADCAST:
		{
			switch (wParam)
			{
			case PBT_APMQUERYSUSPEND:
			{
				s_state.suspended = true;
				return TRUE;
			}
			case PBT_APMRESUMESUSPEND:
			{
				s_state.suspended = false;
				return TRUE;
			}
			}
			break;
		}
		case WM_SYSKEYDOWN:
		{
			// Fullscreen toggle (ALT + ENTER)
			if (wParam == VK_RETURN && (lParam & 0x60000000) == 0x20000000)
			{
				PostMessage(hWnd, WM_TOGGLEFULLSCREEN, 0, 0);
				return 0;
			}
			break;
		}
		case WM_TOGGLEFULLSCREEN:
		{
			if (s_state.fullscreen)
			{
				// Go windowed
				SetWindowLongPtr(hWnd, GWL_STYLE, WS_OVERLAPPEDWINDOW);
				SetWindowLongPtr(hWnd, GWL_EXSTYLE, 0);
				ValidateWindowPlacement(s_state.wp);
				SetWindowPlacement(hWnd, &s_state.wp);
			}
			else
			{
				// Go fullscreen
				GetWindowPlacement(hWnd, &s_state.wp);
				SetWindowLongPtr(hWnd, GWL_STYLE, WS_POPUP);
				SetWindowLongPtr(hWnd, GWL_EXSTYLE, WS_EX_TOPMOST);
				SetWindowPos(hWnd, HWND_TOP, 0, 0, 0, 0,
					SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
				ShowWindow(hWnd, SW_SHOWMAXIMIZED);
			}
			s_state.fullscreen = !s_state.fullscreen;
			return 0;
		}
		case WM_MENUCHAR:
		{
			return MAKELRESULT(0, MNC_CLOSE);
		}
		}

		// See if the game needs to be told to pause or resume
		bool currActive = s_state.focused && !s_state.minimized && !s_state.sizemove && !s_state.suspended;
		if (!currActive && s_state.active)
		{
			g_frameEvents.paused = true;
		}
		else if (currActive && !s_state.active)
		{
			g_frameEvents.resumed = true;
		}
		s_state.active = !currActive;

		return DefWindowProc(hWnd, uMsg, wParam, lParam);
	}
}

int WINAPI wWinMain(_In_ HINSTANCE hInstance, [[maybe_unused]] _In_opt_ HINSTANCE hPrevInstance,
	[[maybe_unused]] _In_ PWSTR pCmdLine, [[maybe_unused]] _In_ int nCmdShow)
{
	THROW_IF_FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
	_MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
	_MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);

	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

	// Window setup
	WNDCLASSEX wc{};
	wc.cbSize = sizeof(wc);
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = &WndProc;
	wc.lpszClassName = WINDOW_CLASS_NAME;
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc.cbWndExtra = sizeof(void*);
	RegisterClassEx(&wc);

	HWND hWnd = CreateWindowEx(0, WINDOW_CLASS_NAME, L"Raycaster", WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT, DEFAULT_WIDTH, DEFAULT_HEIGHT, nullptr, nullptr,
		hInstance, nullptr);
	THROW_LAST_ERROR_IF_NULL(hWnd);

	// Initialize D3D11 resources
	auto pDevice = std::make_unique<Device>();
	pDevice->SetWindowHandle(hWnd);
	pDevice->CreateDeviceResources();

	// Initialize the game
	auto pGame = std::make_unique<Game>();

	// Game loop timing
	StepTimer timer;
	bool gamePaused = false;

	// This timer will be used to benchmark the rendering loop
	LARGE_INTEGER freq;
	QueryPerformanceFrequency(&freq);
	double duration = 0.0;

	ShowWindow(hWnd, SW_SHOWNORMAL);

	// Main message loop
	MSG msg{};
	while (msg.message != WM_QUIT)
	{
		if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
		else
		{
			// Process frame events here (resizing, etc)
			if (g_frameEvents.windowResized)
			{
				int width = g_frameEvents.newWidth;
				int height = g_frameEvents.newHeight;
				pDevice->OnWindowResize(width, height);
				pDevice->CreateWindowSizeDependentResources();
			}
			if (g_frameEvents.paused)
			{
				gamePaused = true;
			}
			if (g_frameEvents.resumed)
			{
				gamePaused = false;
				timer.ResetElapsedTime();
			}

			// Reset all the event flags
			g_frameEvents = {};

			// Run the game loop only if the game isn't paused
			if (gamePaused)
			{
				Sleep(1);
				continue;
			}
			
			timer.Tick([&]() { 
				pGame->Update(timer); 

				// Time the CPU rendering function only
				LARGE_INTEGER t0;
				QueryPerformanceCounter(&t0);
				pGame->Render(timer, pDevice->GetFramebuffer());
				LARGE_INTEGER t1;
				QueryPerformanceCounter(&t1);

				// Exponential smoothing of the frame time
				double newDuration = (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
				if (duration == 0.0)
				{
					duration = newDuration;
				}
				else
				{
					duration = duration * SMOOTHING + newDuration * (1.0 - SMOOTHING);
				};

				// Display the time on the window
				if (timer.GetFrameCount() % 60 == 0)
				{
					char buf[128];
					sprintf_s(buf, "%.2f ms", duration);
					SetWindowTextA(hWnd, buf);
				}
			});
			pDevice->Present();
		}
	}
	
	CoUninitialize();
	return 0;
}