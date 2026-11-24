#include "VoxelizationBase.h"
#include "VoxelizationPass.h"
#include "RayMarchingPass.h"
#include "ReadVoxelPass.h"
#include <filesystem>

namespace
{
// 体素数据目录固定为项目根目录下的 resource。
// 注意：这里使用 Falcor 编译期写入的 FALCOR_PROJECT_DIR，
// 因此仅在编译后不移动源码/构建目录时有效；移动目录后需重新配置构建。
std::string makeResourceFolder()
{
    namespace fs = std::filesystem;
    fs::path dir = Falcor::getProjectDirectory() / "resource";

    std::error_code ec;
    fs::create_directories(dir, ec);

    std::string path = dir.string();
    if (path.empty() || (path.back() != '/' && path.back() != '\\'))
        path += '/';
    return path;
}
} // namespace

extern "C" FALCOR_API_EXPORT void registerPlugin(Falcor::PluginRegistry& registry)
{
    registry.registerClass<RenderPass, RayMarchingPass>();
    registry.registerClass<RenderPass, VoxelizationPass>();
    registry.registerClass<RenderPass, ReadVoxelPass>();
}

uint3 VoxelizationBase::MinFactor = uint3(1, 1, 1);
bool VoxelizationBase::FileUpdated = true;
bool VoxelizationBase::LightChanged = true;
std::string VoxelizationBase::ResourceFolder = makeResourceFolder();
GridData VoxelizationBase::GlobalGridData = {};
ref<Buffer> VoxelizationBase::GBuffer = {};
ref<Buffer> VoxelizationBase::PBuffer = {};
ref<Buffer> VoxelizationBase::OctreeBuffer = {};
uint32_t VoxelizationBase::OctreeMaxDepth = 0;
std::vector<uint32_t> VoxelizationBase::OctreeNodeCounts;

std::random_device rd;
std::mt19937 Random::Generator{ rd() };
std::uniform_real_distribution<double> Random::Distribution{ 0.0, 1.0 };

const std::string kInputDiffuse = "diffuse";
const std::string kInputSpecular = "specular";
const std::string kInputRoughness = "roughness";
const std::string kInputArea = "area";
