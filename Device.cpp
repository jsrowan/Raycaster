#include <array>
#include <cassert>
#include <stdexcept>

#include <d3dcompiler.h>

#ifdef _DEBUG
#include <dxgidebug.h>
#endif

#include "Common.h"
#include "Device.h"

using wil::com_ptr;

namespace
{
    const char* g_shaderSource =
        "Texture2D<float4> g_color : register(t0);\n"
        "struct VSOutput\n"
        "{\n"
        "    float4 pos : SV_Position;\n"
        "    float2 texcoord : Texcoord;\n"
        "};\n"
        "VSOutput VSMain(uint id : SV_VertexID)\n"
        "{\n"
        "    VSOutput output;\n"
        "    output.texcoord.x = (id == 1) ? 2.0 : 0.0;\n"
        "    output.texcoord.y = (id == 2) ? 2.0 : 0.0;\n"
        "    output.pos.x = (id == 1) ?  3.0 : -1.0;\n"
        "    output.pos.y = (id == 2) ? -3.0 :  1.0;\n"
        "    output.pos.zw = float2(1.0, 1.0);\n"
        "    return output;\n"
        "};\n"
        "float4 PSMain(VSOutput input) : SV_Target\n"
        "{\n"
        "    float3 color = g_color.Load(int3(input.pos.xy, 0)).rgb;\n"
        "    return float4(color, 1.0);\n"
        "}\n";

    bool SdkLayersAvailable()
    {
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_NULL, nullptr, D3D11_CREATE_DEVICE_DEBUG,
            nullptr, 0, D3D11_SDK_VERSION, nullptr, nullptr, nullptr);
        return SUCCEEDED(hr);
    }

    com_ptr<ID3DBlob> CompileShader(const char* source, const char* entryPoint, const char* target)
    {
        UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
        flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

        com_ptr<ID3DBlob> pBytecode;
        com_ptr<ID3DBlob> pError;
        HRESULT hr = D3DCompile(source, strlen(source), nullptr, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, 
            entryPoint, target, flags, 0, pBytecode.put(), pError.put());

        // Output specific shader compilation errors if they were generated
        if (pError)
        {
            DBG_PRINT("Shader compilation warning: %s\n", 
                static_cast<const char*>(pError->GetBufferPointer()));
        }

        // Throw if shader compilation failed
        THROW_IF_FAILED(hr);
        return pBytecode;
    }
}

Device::Device() : 
    m_screenViewport{}, m_outputSize(0, 0), m_hWnd(nullptr) { }

void Device::CreateDeviceResources()
{
    UINT creationFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

#ifdef _DEBUG
    if (SdkLayersAvailable())
    {
        // If the project is in a debug build, enable debugging via SDK Layers with this flag
        creationFlags |= D3D11_CREATE_DEVICE_DEBUG;
    }
    else
    {
        OutputDebugStringA("Warning: D3D debug device is not available\n");
    }
#endif

    CreateFactory();

    // Retrieve the hardware adapter and make sure it exists
    auto pAdapter = GetHardwareAdapter();
    if (!pAdapter)
    {
        throw std::runtime_error("Error: No hardware adapter found");
    }

    // Create the D3D11 device object and a corresponding context
    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    THROW_IF_FAILED(D3D11CreateDevice(pAdapter.get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
        creationFlags, &featureLevel, 1, D3D11_SDK_VERSION, m_pDevice.put(),
        nullptr, m_pContext.put()));

#ifdef _DEBUG
    // Configure D3D11 debug device
    auto pDebug = m_pDevice.try_query<ID3D11Debug>();
    if (pDebug)
    {
        auto pInfoQueue = pDebug.try_query<ID3D11InfoQueue>();
        if (pInfoQueue)
        {
            pInfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, true);
            pInfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, true);

            // List of message IDs to supress
            std::array<D3D11_MESSAGE_ID, 1> hide = {
                D3D11_MESSAGE_ID_SETPRIVATEDATA_CHANGINGPARAMS
            };
            D3D11_INFO_QUEUE_FILTER filter{};
            filter.DenyList.pIDList = hide.data();
            filter.DenyList.NumIDs = static_cast<UINT>(hide.size());
            pInfoQueue->AddStorageFilterEntries(&filter);
        }
    }
#endif

    // Create vertex and pixel shaders
    auto pVSBytecode = CompileShader(g_shaderSource, "VSMain", "vs_5_0");
    THROW_IF_FAILED(m_pDevice->CreateVertexShader(pVSBytecode->GetBufferPointer(),
        pVSBytecode->GetBufferSize(), nullptr, m_pVertexShader.put()));

    auto pPSBytecode = CompileShader(g_shaderSource, "PSMain", "ps_5_0");
    THROW_IF_FAILED(m_pDevice->CreatePixelShader(pPSBytecode->GetBufferPointer(),
        pPSBytecode->GetBufferSize(), nullptr, m_pPixelShader.put()));
}

void Device::CreateWindowSizeDependentResources()
{
    // The window handle must be set before CreateWindowSizeDependentResources() is called.
    assert(m_hWnd);

    // Clear the previous window size specific context
    m_pContext->OMSetRenderTargets(0, nullptr, nullptr);
    m_pContext->Flush();
    m_pRTV.reset();
    m_pRenderTarget.reset();

    // Determine the render target size in pixels
    UINT backBufferWidth = static_cast<UINT>(std::max(m_outputSize.first, 1));
    UINT backBufferHeight = static_cast<UINT>(std::max(m_outputSize.second, 1));
    m_framebuffer.Resize(backBufferWidth, backBufferHeight);

    constexpr DXGI_FORMAT backBufferFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
    constexpr UINT backBufferCount = 2;

    if (m_pSwapChain)
    {
        // If the swap chain already exists, resize it
        THROW_IF_FAILED(m_pSwapChain->ResizeBuffers(backBufferCount, backBufferWidth, backBufferHeight,
            backBufferFormat, 0));
    }
    else
    {
        // Create a descriptor for the new swap chain
        DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
        swapChainDesc.Width = backBufferWidth;
        swapChainDesc.Height = backBufferHeight;
        swapChainDesc.Format = backBufferFormat;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.BufferCount = backBufferCount;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.SampleDesc.Quality = 0;
        swapChainDesc.Scaling = DXGI_SCALING_STRETCH;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapChainDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        DXGI_SWAP_CHAIN_FULLSCREEN_DESC fsSwapChainDesc{};
        fsSwapChainDesc.Windowed = TRUE;

        // Create a SwapChain from a Win32 window handle
        THROW_IF_FAILED(m_pFactory->CreateSwapChainForHwnd(m_pDevice.get(), m_hWnd,
            &swapChainDesc, &fsSwapChainDesc, nullptr, m_pSwapChain.put()));

        // This class does not support exclusive full-screen mode and prevents DXGI from responding
        // to the ALT+ENTER shortcut
        THROW_IF_FAILED(m_pFactory->MakeWindowAssociation(m_hWnd, DXGI_MWA_NO_ALT_ENTER));
    }

    // Retrieve the back buffer texture from the swap chain
    THROW_IF_FAILED(m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(m_pRenderTarget.put())));

    // Create the RTV for the swapchain
    D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format = backBufferFormat;
    rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    rtvDesc.Texture2D.MipSlice = 0;
    THROW_IF_FAILED(m_pDevice->CreateRenderTargetView(m_pRenderTarget.get(), &rtvDesc, m_pRTV.put()));

    // Set the 3D rendering viewport to target the entire window
    m_screenViewport = { 0.0f, 0.0f, 
        static_cast<float>(backBufferWidth), static_cast<float>(backBufferHeight),
        0.0f, 1.0f };

    // Create the dynamic texture for CPU rendering
    D3D11_TEXTURE2D_DESC texDesc{};
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texDesc.Width = backBufferWidth;
    texDesc.Height = backBufferHeight;
    texDesc.ArraySize = 1;
    texDesc.MipLevels = 1;
    texDesc.SampleDesc.Count = 1;
    texDesc.SampleDesc.Quality = 0;
    texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    texDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    texDesc.Usage = D3D11_USAGE_DYNAMIC;
    THROW_IF_FAILED(m_pDevice->CreateTexture2D(&texDesc, nullptr, m_pShaderResource.put()));

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    srvDesc.Texture2D.MostDetailedMip = 0;
    THROW_IF_FAILED(m_pDevice->CreateShaderResourceView(m_pShaderResource.get(), &srvDesc, m_pSRV.put()));
}

void Device::OnWindowResize(int width, int height)
{
    if ((width == m_outputSize.first) && (height == m_outputSize.second))
    {
        return;
    }
    m_outputSize.first = width;
    m_outputSize.second = height;
    CreateWindowSizeDependentResources();
}

com_ptr<IDXGIAdapter1> Device::GetHardwareAdapter()
{
    // Get the first available hardware adapter
    com_ptr<IDXGIAdapter1> pAdapter;
    for (UINT adapterIndex = 0;
        SUCCEEDED(m_pFactory->EnumAdapters1(
            adapterIndex,
            pAdapter.put()));
        adapterIndex++)
    {
        DXGI_ADAPTER_DESC1 desc;
        THROW_IF_FAILED(pAdapter->GetDesc1(&desc));

        // Don't select the Basic Render Driver adapter
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
        {
            continue;
        }
        DBG_PRINT("Direct3D Adapter (%u): VID:%04X, PID:%04X - %ls\n", adapterIndex,
            desc.VendorId, desc.DeviceId, desc.Description);
        break;
    }
    return pAdapter;
}

void Device::CreateFactory()
{
    bool debugDXGI = false;
#ifdef _DEBUG
    {
        com_ptr<IDXGIInfoQueue> pInfoQueue;
        if (SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(pInfoQueue.put()))))
        {
            debugDXGI = true;
            THROW_IF_FAILED(CreateDXGIFactory2(DXGI_CREATE_FACTORY_DEBUG,
                IID_PPV_ARGS(m_pFactory.put())));

            pInfoQueue->SetBreakOnSeverity(DXGI_DEBUG_ALL,
                DXGI_INFO_QUEUE_MESSAGE_SEVERITY_ERROR, true);
            pInfoQueue->SetBreakOnSeverity(DXGI_DEBUG_ALL,
                DXGI_INFO_QUEUE_MESSAGE_SEVERITY_CORRUPTION, true);

            std::array<DXGI_INFO_QUEUE_MESSAGE_ID, 1> hide = {
                80  // IDXGISwapChain::GetContainingOutput: The swapchain's adapter does not control 
                    // the output on which the swapchain's window resides.
            };
            DXGI_INFO_QUEUE_FILTER filter{};
            filter.DenyList.pIDList = hide.data();
            filter.DenyList.NumIDs = static_cast<UINT>(hide.size());
            pInfoQueue->AddStorageFilterEntries(DXGI_DEBUG_DXGI, &filter);
        }
    }
#endif
    if (!debugDXGI)
    {
        THROW_IF_FAILED(CreateDXGIFactory1(IID_PPV_ARGS(m_pFactory.put())));
    }
}

void Device::Present()
{
    // Perform the CPU to GPU copy
    D3D11_MAPPED_SUBRESOURCE subresource;
    THROW_IF_FAILED(m_pContext->Map(m_pShaderResource.get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &subresource));
    char* pDst = static_cast<char*>(subresource.pData);
    for (int r = 0; r < m_framebuffer.Height(); r++)
    {
        memcpy(pDst, &m_framebuffer(r, 0), sizeof(m_framebuffer(0, 0)) * m_framebuffer.Width());
        pDst += subresource.RowPitch;
    }
    m_pContext->Unmap(m_pShaderResource.get(), 0);

    m_pContext->PSSetShader(m_pPixelShader.get(), nullptr, 0);
    m_pContext->VSSetShader(m_pVertexShader.get(), nullptr, 0);
    m_pContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // Bind texture
    auto* pSRV = m_pSRV.get();
    m_pContext->PSSetShaderResources(0, 1, &pSRV);

    auto* pRTV = m_pRTV.get();
    m_pContext->OMSetRenderTargets(1, &pRTV, nullptr);
    m_pContext->RSSetViewports(1, &m_screenViewport);
    m_pContext->Draw(3, 0);

    THROW_IF_FAILED(m_pSwapChain->Present(1, 0));

    // Unbind the SRV so that the CPU can write to it in the next frame
    ID3D11ShaderResourceView* pNull = nullptr;
    m_pContext->PSSetShaderResources(0, 1, &pNull);
}
