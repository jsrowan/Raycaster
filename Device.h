#pragma once

#include <vector>

#include <d3d11_1.h>
#include <dxgi1_6.h>
#include <wil/com.h>

#include "Common.h"

class Device
{
public:
    Device();

    Device(const Device& other) = delete;
    Device& operator=(const Device& other) = delete;

    void CreateDeviceResources();
    void CreateWindowSizeDependentResources();
    void Present();
    void OnWindowResize(int width, int height);
    void SetWindowHandle(HWND hWnd) { m_hWnd = hWnd; }

    const Framebuffer& GetFramebuffer() const { return m_framebuffer; }
    Framebuffer& GetFramebuffer() { return m_framebuffer; }

private:
    // D3D11 objects
    wil::com_ptr<IDXGIFactory2> m_pFactory;
    wil::com_ptr<ID3D11Device> m_pDevice;
    wil::com_ptr<ID3D11DeviceContext> m_pContext;
    wil::com_ptr<IDXGISwapChain1> m_pSwapChain;

    // Objects for rendering
    wil::com_ptr<ID3D11Texture2D> m_pRenderTarget;
    wil::com_ptr<ID3D11RenderTargetView> m_pRTV;
    wil::com_ptr<ID3D11Texture2D> m_pShaderResource;
    wil::com_ptr<ID3D11ShaderResourceView> m_pSRV;
    wil::com_ptr<ID3D11VertexShader> m_pVertexShader;
    wil::com_ptr<ID3D11PixelShader> m_pPixelShader;
    D3D11_VIEWPORT m_screenViewport;

    // CPU framebuffer
    Framebuffer m_framebuffer;

    // Cached properties
    HWND m_hWnd;
    std::pair<int, int> m_outputSize;

    void CreateFactory();
    wil::com_ptr<IDXGIAdapter1> GetHardwareAdapter();
};
