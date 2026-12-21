#include "wheel_input.h"

#include <iostream>

#include "twist_input.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <directmanipulation.h>
#include <wrl/client.h>

#ifndef DM_POINTERHITTEST
#define DM_POINTERHITTEST 0x0250
#endif
#endif

namespace
{
	std::vector<WheelEvent> g_events;   // filled while SFML pumps messages from pollEvent, so render thread only
	TouchpadDelta g_delta;

#ifdef _WIN32
	using Microsoft::WRL::ComPtr;

	WNDPROC g_previous = nullptr;

	ComPtr<IDirectManipulationManager>              g_manager;
	ComPtr<IDirectManipulationUpdateManager>        g_update;
	ComPtr<IDirectManipulationViewport>             g_viewport;
	ComPtr<IDirectManipulationViewportEventHandler> g_handler;
	DWORD g_cookie = 0;

	float g_width = 0.f, g_height = 0.f;

	HWND g_window = nullptr;
	float g_last_scale = 1.f, g_last_tx = 0.f, g_last_ty = 0.f;

	DIRECTMANIPULATION_STATUS g_status = DIRECTMANIPULATION_BUILDING;
	ULONGLONG g_last_activity = 0;

	// The content transform is cumulative, so deltas are taken against the last update. The pan is how far the
	// window centre moved, which keeps a pinch (which scales about the fingers) from also reading as a pan.
	void reset_tracking()
	{
		g_last_scale = 1.f;
		g_last_tx = 0.f;
		g_last_ty = 0.f;
	}

	class Handler final : public IDirectManipulationViewportEventHandler
	{
		LONG m_refs_ = 1;

	public:
		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override
		{
			if (riid == __uuidof(IUnknown) || riid == __uuidof(IDirectManipulationViewportEventHandler))
			{
				*out = static_cast<IDirectManipulationViewportEventHandler*>(this);
				AddRef();
				return S_OK;
			}
			*out = nullptr;
			return E_NOINTERFACE;
		}
		ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&m_refs_)); }
		ULONG STDMETHODCALLTYPE Release() override
		{
			const ULONG refs = static_cast<ULONG>(InterlockedDecrement(&m_refs_));
			if (refs == 0)
				delete this;
			return refs;
		}

		HRESULT STDMETHODCALLTYPE OnViewportStatusChanged(IDirectManipulationViewport* viewport,
			DIRECTMANIPULATION_STATUS current, DIRECTMANIPULATION_STATUS previous) override
		{
			g_status = current;
			g_last_activity = GetTickCount64();

			// Gesture and inertia are over: put the content back at the origin so the next gesture starts clean
			if (current == DIRECTMANIPULATION_READY
				&& (previous == DIRECTMANIPULATION_RUNNING || previous == DIRECTMANIPULATION_INERTIA))
			{
				reset_tracking();
				viewport->ZoomToRect(0.f, 0.f, g_width, g_height, FALSE);
			}
			return S_OK;
		}

		HRESULT STDMETHODCALLTYPE OnViewportUpdated(IDirectManipulationViewport*) override { return S_OK; }

		HRESULT STDMETHODCALLTYPE OnContentUpdated(IDirectManipulationViewport*, IDirectManipulationContent* content) override
		{
			float t[6]{};
			if (FAILED(content->GetContentTransform(t, 6)) || !(t[0] > 0.f))
				return S_OK;

			const float scale = t[0];
			const float k = scale / g_last_scale;

			POINT p{};
			GetCursorPos(&p);
			ScreenToClient(g_window, &p);

			// Movement of the content point under the cursor; a pure zoom about the cursor gives 0
			g_delta.pan_x += t[4] - k * g_last_tx + (k - 1.f) * static_cast<float>(p.x);
			g_delta.pan_y += t[5] - k * g_last_ty + (k - 1.f) * static_cast<float>(p.y);
			g_delta.zoom *= k;

			g_last_scale = scale;
			g_last_tx = t[4];
			g_last_ty = t[5];

			g_last_activity = GetTickCount64();

			return S_OK;
		}
	};

	void touchpad_shutdown()
	{
		g_viewport.Reset();
		g_handler.Reset();
		g_update.Reset();
		g_manager.Reset();
		g_status = DIRECTMANIPULATION_BUILDING;
		g_delta = {};
	}

	bool touchpad_init(const HWND window)
	{
		touchpad_shutdown();

		const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		if (FAILED(com) && com != RPC_E_CHANGED_MODE)   // already initialised another way is fine
			return false;

		RECT client{};
		GetClientRect(window, &client);
		g_width = static_cast<float>(client.right);
		g_height = static_cast<float>(client.bottom);
		if (!(g_width > 0.f) || !(g_height > 0.f))
			return false;

		g_window = window;

		reset_tracking();

		if (FAILED(CoCreateInstance(__uuidof(DirectManipulationManager), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_manager))))
			return false;
		if (FAILED(g_manager->GetUpdateManager(IID_PPV_ARGS(&g_update))))
			return false;
		if (FAILED(g_manager->Activate(window)))
			return false;
		if (FAILED(g_manager->CreateViewport(nullptr, window, IID_PPV_ARGS(&g_viewport))))
			return false;

		// Translation both ways, scaling, and inertia for both. No rails: rails are what would lock a gesture to one axis.
		const auto config = static_cast<DIRECTMANIPULATION_CONFIGURATION>(
			DIRECTMANIPULATION_CONFIGURATION_INTERACTION | DIRECTMANIPULATION_CONFIGURATION_TRANSLATION_X
			| DIRECTMANIPULATION_CONFIGURATION_TRANSLATION_Y | DIRECTMANIPULATION_CONFIGURATION_TRANSLATION_INERTIA
			| DIRECTMANIPULATION_CONFIGURATION_SCALING | DIRECTMANIPULATION_CONFIGURATION_SCALING_INERTIA);

		const RECT viewport_rect{ 0, 0, client.right, client.bottom };
		g_handler.Attach(new Handler);

		if (FAILED(g_viewport->ActivateConfiguration(config))
			|| FAILED(g_viewport->SetViewportOptions(DIRECTMANIPULATION_VIEWPORT_OPTIONS_MANUALUPDATE))
			|| FAILED(g_viewport->AddEventHandler(window, g_handler.Get(), &g_cookie))
			|| FAILED(g_viewport->SetViewportRect(&viewport_rect))
			|| FAILED(g_viewport->Enable()))
		{
			touchpad_shutdown();
			return false;
		}

		g_update->Update(nullptr);
		return true;
	}

	LRESULT CALLBACK wheel_proc(const HWND window, const UINT message, const WPARAM w, const LPARAM l)
	{
		if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL)
		{
			const int raw = GET_WHEEL_DELTA_WPARAM(w);
			const int keys = GET_KEYSTATE_WPARAM(w);
			g_events.push_back({ static_cast<float>(raw) / 120.f, message == WM_MOUSEHWHEEL,
				(keys & MK_CONTROL) != 0, (keys & MK_SHIFT) != 0, raw % 120 != 0 });
		}
		else if (message == DM_POINTERHITTEST && g_viewport)
		{
			// A touchpad contact: hand it to DirectManipulation
			const UINT32 pointer = GET_POINTERID_WPARAM(w);
			POINTER_INPUT_TYPE type{};
			if (GetPointerType(pointer, &type) && type == PT_TOUCHPAD)
			{
				static bool announced = false;
				if (!announced)
				{
					announced = true;
					std::cout << "[INFO]: touchpad contact received, DirectManipulation is handling it\n";
				}
				g_viewport->SetContact(pointer);
			}
		}
		if (message == WM_INPUT)
			handle_twist_input(l);

		return CallWindowProcW(g_previous, window, message, w, l);
	}
#endif
}

void install_wheel_hook(const sf::WindowHandle window)
{
#ifdef _WIN32
	register_twist_input(window);

	g_previous = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&wheel_proc)));

	if (!touchpad_init(window))
		std::cout << "[INFO]: DirectManipulation unavailable, trackpad uses wheel messages\n";
#else
	static_cast<void>(window);
#endif
}

std::vector<WheelEvent> take_wheel_events()
{
	std::vector<WheelEvent> out;
	out.swap(g_events);
	return out;
}

void update_touchpad()
{
#ifdef _WIN32
	if (g_update)
		g_update->Update(nullptr);
#endif
}

TouchpadDelta take_touchpad_delta()
{
	const TouchpadDelta out = g_delta;
	g_delta = {};
	return out;
}

bool touchpad_active()
{
#ifdef _WIN32
	if (!g_viewport)
		return false;
	return g_status == DIRECTMANIPULATION_RUNNING || g_status == DIRECTMANIPULATION_INERTIA
		|| GetTickCount64() - g_last_activity < 400;
#else
	return false;
#endif
}