#include "ReadVoxelPass.h"
#include "VoxelFileIO.h"
#include "Shading.slang"
#include "RenderGraph/RenderPassStandardFlags.h"

namespace
{
const std::string kPrepareProgramFile = "RenderPasses/Voxelization/PrepareShadingData.cs.slang";
}; // namespace

ReadVoxelPass::ReadVoxelPass(ref<Device> pDevice, const Properties& props) : RenderPass(pDevice), gridData(VoxelizationBase::GlobalGridData)
{
    mComplete = true;
    mOptionsChanged = false;
    selectedFile = 0;
    mpDevice = pDevice;
}

RenderPassReflection ReadVoxelPass::reflect(const CompileData& compileData)
{
    RenderPassReflection reflector;

    reflector.addInput("dummy", "Dummy")
        .bindFlags(ResourceBindFlags::ShaderResource)
        .format(ResourceFormat::RGBA32Float)
        .texture2D(0, 0, 1, 1);

    reflector.addOutput("dummy", "Dummy")
        .bindFlags(ResourceBindFlags::RenderTarget)
        .format(ResourceFormat::RGBA32Float)
        .texture2D(0, 0, 1, 1);

    return reflector;
}

void ReadVoxelPass::execute(RenderContext* pRenderContext, const RenderData& renderData)
{
    if (mComplete)
        return;

    auto& dict = renderData.getDictionary();
    if (mOptionsChanged)
    {
        auto flags = dict.getValue(kRenderPassRefreshFlags, RenderPassRefreshFlags::None);
        dict[Falcor::kRenderPassRefreshFlags] = flags | Falcor::RenderPassRefreshFlags::RenderOptionsChanged;
        mOptionsChanged = false;
    }

    if (!mPreparePass)
    {
        ProgramDesc desc;
        desc.addShaderModules(mpScene->getShaderModules());
        desc.addShaderLibrary(kPrepareProgramFile).csEntry("main");
        desc.addTypeConformances(mpScene->getTypeConformances());

        DefineList defines;
        defines.add(mpScene->getSceneDefines());
        mPreparePass = ComputePass::create(mpDevice, desc, defines, true);
    }

    GridData& gd = VoxelizationBase::GlobalGridData;

    VoxelFileData fileData;
    if (!VoxelFileIO::read(filePaths[selectedFile], fileData))
        return;
    gd = fileData.gridData;
    uint32_t maxDepth = fileData.maxDepth;
    uint32_t totalNodes = (uint32_t)fileData.octreeNodes.size();
    const auto& voxelData = fileData.voxelData;

    // Create GPU buffer for octree nodes
    auto pOctreeBuffer = mpDevice->createStructuredBuffer(sizeof(OctreeNode), totalNodes, ResourceBindFlags::ShaderResource);
    pOctreeBuffer->setBlob(fileData.octreeNodes.data(), 0, totalNodes * sizeof(OctreeNode));

    // Create temp VoxelData buffer and upload
    auto pVoxelDataBuffer = mpDevice->createStructuredBuffer(sizeof(VoxelData), gd.solidVoxelCount, ResourceBindFlags::ShaderResource);
    pVoxelDataBuffer->setBlob(voxelData.data(), 0, gd.solidVoxelCount * sizeof(VoxelData));

    // Create gBuffer/pBuffer
    auto pGBuffer = mpDevice->createStructuredBuffer(
        sizeof(TEBSDF), gd.solidVoxelCount, ResourceBindFlags::ShaderResource | ResourceBindFlags::UnorderedAccess
    );
    auto pPBuffer = mpDevice->createStructuredBuffer(
        sizeof(Ellipsoid), gd.solidVoxelCount, ResourceBindFlags::ShaderResource | ResourceBindFlags::UnorderedAccess
    );

    // Prepare pass: split VoxelData into TEBSDF and Ellipsoid
    {
        ShaderVar var = mPreparePass->getRootVar();
        var["voxelDataBuffer"] = pVoxelDataBuffer;
        var[kGBuffer] = pGBuffer;
        var[kPBuffer] = pPBuffer;

        auto cb = var["CB"];
        cb["voxelCount"] = (uint)gd.solidVoxelCount;

        uint dispatchX = (gd.solidVoxelCount + 255) / 256;
        if (dispatchX > 0)
            mPreparePass->execute(pRenderContext, uint3(dispatchX, 1, 1));
    }
    // Store in statics
    VoxelizationBase::GBuffer = pGBuffer;
    VoxelizationBase::PBuffer = pPBuffer;
    VoxelizationBase::OctreeBuffer = pOctreeBuffer;
    VoxelizationBase::OctreeMaxDepth = maxDepth;
    VoxelizationBase::OctreeNodeCounts = std::move(fileData.nodeCounts);

    pRenderContext->submit(true);
    mComplete = true;
}

void ReadVoxelPass::compile(RenderContext* pRenderContext, const CompileData& compileData) {}

void ReadVoxelPass::renderUI(Gui::Widgets& widget)
{
    if (VoxelizationBase::FileUpdated)
    {
        filePaths = VoxelFileIO::listFiles();
        VoxelizationBase::FileUpdated = false;
    }
    Gui::DropdownList list;
    for (uint i = 0; i < filePaths.size(); i++)
    {
        list.push_back({i, filePaths[i].filename().string()});
    }
    widget.dropdown("File", list, selectedFile);

    if (mpScene && !filePaths.empty() && widget.button("Read"))
    {
        if (VoxelFileIO::readHeader(filePaths[selectedFile], gridData))
        {
            requestRecompile();
            mComplete = false;
            mOptionsChanged = true;
        }
    }

    widget.text("Voxel Size: " + ToString(gridData.voxelSize));
    widget.text("Voxel Count: " + ToString((int3)gridData.voxelCount));
    widget.text("Block Count: " + ToString((int3)gridData.blockCount3D()));
    widget.text("Hyper Block Count: " + ToString((int3)gridData.hyperBlockCount3D()));
    widget.text("Grid Min: " + ToString(gridData.gridMin));
    widget.text("Solid Voxel Count: " + std::to_string(gridData.solidVoxelCount));
    widget.text("Solid Rate: " + formatSolidRate(gridData, VoxelizationBase::OctreeNodeCounts));
    widget.text("Max Polygon Count: " + std::to_string(gridData.maxPolygonCount));
    widget.text("Total Polygon Count: " + std::to_string(gridData.totalPolygonCount));

    if (VoxelizationBase::OctreeMaxDepth > 0)
    {
        widget.text("Octree Max Depth: " + std::to_string(VoxelizationBase::OctreeMaxDepth));
        uint32_t totalNodes = 0;
        for (auto c : VoxelizationBase::OctreeNodeCounts)
            totalNodes += c;
        widget.text("Octree Total Nodes: " + std::to_string(totalNodes));
    }
}

void ReadVoxelPass::setScene(RenderContext* pRenderContext, const ref<Scene>& pScene)
{
    mpScene = pScene;
}
