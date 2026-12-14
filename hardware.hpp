#pragma once
#include <dxgi1_6.h>
#include <d3d12.h>
#include <d3d11.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.AI.MachineLearning.h>
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3d12.lib")
namespace ml=winrt::Windows::AI::MachineLearning;
struct Hardware
{
    winrt::com_ptr<IDXGIAdapter1> gpu;
    W name;
    Hardware()
    {
#ifdef WT_TEST_NO_GPU
        return;
#endif
        winrt::com_ptr<IDXGIFactory1> factory;
        winrt::check_hresult(CreateDXGIFactory1(__uuidof(IDXGIFactory1),factory.put_void()));
        size_t best=0;
        for (UINT i=0;;++i)
        {
            winrt::com_ptr<IDXGIAdapter1> adapter;
            HRESULT hr=factory->EnumAdapters1(i,adapter.put());
            if (hr==DXGI_ERROR_NOT_FOUND) break;
            winrt::check_hresult(hr);
            DXGI_ADAPTER_DESC1 desc{};
            winrt::check_hresult(adapter->GetDesc1(&desc));
            if (desc.Flags & (DXGI_ADAPTER_FLAG_SOFTWARE|DXGI_ADAPTER_FLAG_REMOTE)) continue;
            winrt::com_ptr<ID3D12Device> probe;
            D3D12_FEATURE_DATA_ARCHITECTURE arch{};
            bool discrete=desc.DedicatedVideoMemory>=512ull*1024*1024;
            if (SUCCEEDED(D3D12CreateDevice(adapter.get(),D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),probe.put_void())) &&
                SUCCEEDED(probe->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&arch,sizeof(arch))))
                discrete=!arch.UMA;
            if (discrete && (!gpu || desc.DedicatedVideoMemory>best))
            {
                gpu=adapter;
                name=desc.Description;
                best=desc.DedicatedVideoMemory;
            }
        }
    }
    ml::LearningModelDevice device() const
    {
        if (!gpu) return ml::LearningModelDevice(ml::LearningModelDeviceKind::Cpu);
        winrt::com_ptr<ID3D11Device> native;
        winrt::check_hresult(D3D11CreateDevice(gpu.get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,native.put(),nullptr,nullptr));
        winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice bridge{nullptr};
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(native.as<IDXGIDevice>().get(),
            reinterpret_cast<IInspectable**>(winrt::put_abi(bridge))));
        return ml::LearningModelDevice::CreateFromDirect3D11Device(bridge);
    }
};
