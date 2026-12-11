#include "pch.h"
#include "GameCore.h"
#include "GraphicsCore.h"
#include "SystemTime.h"
#include "TextRenderer.h"
#include "GameInput.h"
#include "CommandContext.h"
#include "RootSignature.h"
#include "PipelineState.h"
#include "BufferManager.h"
#include "Camera.h"
#include "CameraController.h"
#include "CompiledShaders/RaymarchingCS.h"
#include <memory>
#include "gdcmImageReader.h"

#define LOG(...) do { printf(__VA_ARGS__); Utility::Printf(__VA_ARGS__); } while (0)

static void TestGdcm()
{
    gdcm::ImageReader reader;
    reader.SetFileName("Assets/Dicom/Toshiba_Aquilion/1.2.392.200036.9116.2.6.1.48.1215708991.1267687886.898476.dcm");
    if (!reader.Read()) { LOG("GDCM: could not read file\n"); return; }

    const gdcm::Image& img = reader.GetImage();
    const unsigned int* d = img.GetDimensions();
    LOG("GDCM: %u x %u, slope %f, intercept %f\n",
        d[0], d[1], img.GetSlope(), img.GetIntercept());
}
using namespace GameCore;
using namespace Graphics;
using namespace  Math;
namespace
{
    RootSignature mainRS;

    ComputePSO raymarchingCS(L"Raymarching CS");
    Texture volumeTex;

    Camera camera;
    std::unique_ptr<CameraController> cameraController;
	float camFOV = 0.78f;
    float speed = 0.1f;
    struct RayParams
    {
        float camPos[3];   float fovTan;
        float camFwd[3];   float aspect;
        float camRight[3]; float pad0;
        float camUp[3];    float pad1;
        uint32_t screenSize[2]; uint32_t pad2[2];
    };

    //Linear clamp sampler
    D3D12_SAMPLER_DESC samplerDesc{
        D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 0, 0, D3D12_COMPARISON_FUNC_NONE,
        { 0, 0, 0, 1 }, 0, 0
    };
}
class VolumeInspector : public GameCore::IGameApp
{
public:

    VolumeInspector()
    {
    }
    
    virtual void Startup( void ) override;
    virtual void Cleanup( void ) override;

    virtual void Update( float deltaT ) override;
    virtual void RenderScene( void ) override;

private:
};

CREATE_APPLICATION( VolumeInspector )

#define CreatePSO( ObjName, ShaderByteCode ) \
    ObjName.SetRootSignature(mainRS); \
    ObjName.SetComputeShader(ShaderByteCode, sizeof(ShaderByteCode) ); \
    ObjName.Finalize();


void VolumeInspector::Startup( void )
{
    // Setup your data
    //Camera
    
    camera.SetEyeAtUp(Vector3(0, 0, 2.5f), Vector3(kZero), Vector3(kYUnitVector));
    camera.SetPerspectiveMatrix(camFOV,
        (float)g_SceneColorBuffer.GetHeight() / g_SceneColorBuffer.GetWidth(), 0.1f, 100.0f);
    camera.Update();
    auto* fps = new FlyingFPSCamera(camera, Vector3(kYUnitVector));
    fps->SetSpeed(100.f);
    cameraController.reset(fps);
    //Textures
    {
		const uint32_t W = 128, H = 128, D = 128;
        std::vector<uint8_t> data(W * H * D * 4);

        for (uint32_t z = 0; z < D; z++)
        {
            for (uint32_t y = 0; y < H; y++)
            {
                for (uint32_t x = 0; x < W; x++)
                {
                    // voxel position in [-1, 1], with 0 at the center of the volume
                    float fx = ((x + 0.5f) / W) * 2.0f - 1.0f;
                    float fy = ((y + 0.5f) / H) * 2.0f - 1.0f;
                    float fz = ((z + 0.5f) / D) * 2.0f - 1.0f;

                    // distance from the center: 0 at the center, 1 at the faces
                    float dist = Length(Vector3(fx, fy, fz));
                    float alpha = Clamp(1.0f - dist / 0.9f, 0.0f, 1.0f);
                    // Initialize voxel data (example: simple gradient)
                    uint32_t idx = (z * H + y) * W + x;
                    data[idx * 4 + 0] = (uint8_t)(x * 255 / (W - 1));
                    data[idx * 4 + 1] = (uint8_t)(y * 255 / (H - 1));
                    data[idx * 4 + 2] = (uint8_t)(z * 255 / (D - 1));
                    data[idx * 4 + 3] = (uint8_t)( alpha * 255); //test alpha
                }
            }
        }
        volumeTex.Create3DTex(W * 4, W, H, D, DXGI_FORMAT_R8G8B8A8_UNORM, data.data());

        TestGdcm();
    }

	//Root signature
    mainRS.Reset(3, 1);
 
    mainRS[0].InitAsDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 0, 1);
    mainRS[1].InitAsConstants(1, sizeof(RayParams) / 4);
    mainRS[2].InitAsDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1);
	mainRS.InitStaticSampler(0, samplerDesc);
    //mainRS[1].InitAsDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);

    mainRS.Finalize(L"Raymarching RS");

    //PSO's
    CreatePSO(raymarchingCS, g_pRaymarchingCS);
}

void VolumeInspector::Cleanup( void )
{
    // Free up resources in an orderly fashion
	volumeTex.Destroy();
}

void VolumeInspector::Update( float deltaT )
{
    ScopedTimer _prof(L"Update State");
    cameraController->Update(deltaT);
    // Update something
}

void VolumeInspector::RenderScene( void )
{
    GraphicsContext& gfxContext = GraphicsContext::Begin(L"Scene Render");
    ComputeContext& Context = gfxContext.GetComputeContext();

    RayParams p = {};
    XMStoreFloat3((XMFLOAT3*)p.camPos, camera.GetPosition());
    XMStoreFloat3((XMFLOAT3*)p.camFwd, camera.GetForwardVec());
    XMStoreFloat3((XMFLOAT3*)p.camRight, camera.GetRightVec());
    XMStoreFloat3((XMFLOAT3*)p.camUp, camera.GetUpVec());
    p.fovTan = tanf(camFOV * 0.5f);
    p.aspect = (float)g_SceneColorBuffer.GetWidth() / g_SceneColorBuffer.GetHeight();
    p.screenSize[0] = g_SceneColorBuffer.GetWidth();
    p.screenSize[1] = g_SceneColorBuffer.GetHeight();
    // Rendering something

    Context.SetRootSignature(mainRS);
    Context.SetConstantArray(1, sizeof(p) / 4, &p);
    Context.SetPipelineState(raymarchingCS);
    //gfxContext.ClearColor(g_SceneColorBuffer);
    gfxContext.TransitionResource(g_SceneColorBuffer, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, true);
    gfxContext.TransitionResource(volumeTex, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, true);
    Context.SetDynamicDescriptors(0, 0, 1, &g_SceneColorBuffer.GetUAV());
    Context.SetDynamicDescriptors(2, 0, 1, &volumeTex.GetSRV());
    Context.Dispatch2D(g_SceneColorBuffer.GetWidth(), g_SceneColorBuffer.GetHeight(), 8, 8);


    //gfxContext.TransitionResource(g_SceneColorBuffer, D3D12_RESOURCE_STATE_RENDER_TARGET, true);
    //gfxContext.SetRenderTarget(g_SceneColorBuffer.GetRTV());
    //gfxContext.SetViewportAndScissor(0, 0, g_SceneColorBuffer.GetWidth(), g_SceneColorBuffer.GetHeight());

	gfxContext.Finish();

    
}
