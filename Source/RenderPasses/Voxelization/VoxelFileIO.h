#pragma once
#include "VoxelizationBase.h"

#include <filesystem>
#include <string>
#include <vector>

using namespace Falcor;

// 体素文件的一次完整读取结果。
// 文件布局：GridData | maxDepth | nodeCounts[maxDepth+1] | octreeNodes[] | voxelData[]。
// voxelData 数量等于 GridData::solidVoxelCount，也等于八叉树节点总数。
struct VoxelFileData
{
    GridData gridData = {};
    uint32_t maxDepth = 0;
    std::vector<uint32_t> nodeCounts;
    std::vector<OctreeNode> octreeNodes;
    std::vector<VoxelData> voxelData;
};

namespace VoxelFileIO
{
    // 由场景名、网格分辨率与采样频率生成体素文件名（不含目录）。
    std::string makeFileName(const std::filesystem::path& scenePath, uint3 voxelCount, uint sampleFrequency);

    // 写体素文件。pVoxelData 指向 GPU readback 得到的 VoxelData 数组。
    bool write(
        const std::string& fileName,
        const GridData& gridData,
        uint32_t maxDepth,
        const std::vector<uint32_t>& nodeCounts,
        const std::vector<OctreeNode>& octreeNodes,
        const void* pVoxelData,
        size_t voxelDataCount
    );

    // 读完整体素文件，失败时返回 false。
    bool read(const std::filesystem::path& path, VoxelFileData& out);

    // 只读 GridData 头部，供 UI 的 Read 按钮在真正加载前获取网格信息。
    bool readHeader(const std::filesystem::path& path, GridData& out);

    // 扫描资源目录下的全部普通文件。
    std::vector<std::filesystem::path> listFiles();

    // 估算只保留 0..depth 层节点时的数据大小（字节）。节点数取 nodeCounts 的前缀和。
    size_t estimateDataSize(uint32_t depth, const std::vector<uint32_t>& nodeCounts);
} // namespace VoxelFileIO
