#include "VoxelFileIO.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>

namespace
{
// 去掉场景名首尾的非字母数字字符，避免文件名中出现路径分隔符等。
std::string trimNonAlnumEnds(std::string s)
{
    auto isAlnum = [](unsigned char c) { return std::isalnum(c) != 0; };

    size_t b = 0;
    while (b < s.size() && !isAlnum(static_cast<unsigned char>(s[b])))
        b++;
    size_t e = s.size();
    while (e > b && !isAlnum(static_cast<unsigned char>(s[e - 1])))
        e--;
    return s.substr(b, e - b);
}

bool tryRead(std::ifstream& f, size_t& offset, size_t bytes, void* dst, size_t fileSize)
{
    if (offset + bytes > fileSize)
        return false;
    if (dst)
    {
        f.seekg(offset, std::ios::beg);
        f.read(reinterpret_cast<char*>(dst), bytes);
    }
    offset += bytes;
    return true;
}
} // namespace

std::string VoxelFileIO::makeFileName(const std::filesystem::path& scenePath, uint3 voxelCount, uint sampleFrequency)
{
    std::ostringstream oss;
    oss << trimNonAlnumEnds(scenePath.stem().string());
    oss << "_";
    oss << ToString((int3)voxelCount);
    oss << "_";
    oss << std::to_string(sampleFrequency);
    oss << "_hier.bin";
    return oss.str();
}

bool VoxelFileIO::write(
    const std::string& fileName,
    const GridData& gridData,
    uint32_t maxDepth,
    const std::vector<uint32_t>& nodeCounts,
    const std::vector<OctreeNode>& octreeNodes,
    const void* pVoxelData,
    size_t voxelDataCount
)
{
    std::error_code ec;
    std::filesystem::create_directories(VoxelizationBase::ResourceFolder, ec);

    std::filesystem::path path = std::filesystem::path(VoxelizationBase::ResourceFolder) / fileName;
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open())
    {
        logWarning("Failed to open voxel file for writing: " + path.string());
        return false;
    }

    f.write(reinterpret_cast<const char*>(&gridData), sizeof(GridData));
    f.write(reinterpret_cast<const char*>(&maxDepth), sizeof(uint32_t));
    f.write(reinterpret_cast<const char*>(nodeCounts.data()), nodeCounts.size() * sizeof(uint32_t));
    f.write(reinterpret_cast<const char*>(octreeNodes.data()), octreeNodes.size() * sizeof(OctreeNode));
    f.write(reinterpret_cast<const char*>(pVoxelData), voxelDataCount * sizeof(VoxelData));

    f.close();
    VoxelizationBase::FileUpdated = true;
    return true;
}

bool VoxelFileIO::read(const std::filesystem::path& path, VoxelFileData& out)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open())
        return false;

    std::cout << "Reading voxel data from: " << path.string() << std::endl;
    size_t fileSize = std::filesystem::file_size(path);
    size_t offset = 0;

    if (!tryRead(f, offset, sizeof(GridData), &out.gridData, fileSize))
        return false;
    if (!tryRead(f, offset, sizeof(uint32_t), &out.maxDepth, fileSize))
        return false;

    out.nodeCounts.resize(out.maxDepth + 1);
    if (!tryRead(f, offset, out.nodeCounts.size() * sizeof(uint32_t), out.nodeCounts.data(), fileSize))
        return false;

    uint32_t totalNodes = 0;
    for (uint32_t count : out.nodeCounts)
        totalNodes += count;
    std::cout << "Octree: maxDepth=" << out.maxDepth << ", totalNodes=" << totalNodes;

    out.octreeNodes.resize(totalNodes);
    if (!tryRead(f, offset, totalNodes * sizeof(OctreeNode), out.octreeNodes.data(), fileSize))
        return false;

    // 写入端按 solidVoxelCount 写 VoxelData（它等于八叉树节点总数）。
    out.voxelData.resize(out.gridData.solidVoxelCount);
    if (!tryRead(f, offset, out.voxelData.size() * sizeof(VoxelData), out.voxelData.data(), fileSize))
        return false;

    float maxArea = 0, minArea = FLT_MAX;
    uint zeroAreaCount = 0;
    for (const auto& vd : out.voxelData)
    {
        float a = vd.ABSDF.area;
        maxArea = std::max(maxArea, a);
        minArea = std::min(minArea, a);
        if (a <= 0)
            zeroAreaCount++;
    }
    std::cout << "VoxelData area: min=" << minArea << " max=" << maxArea
              << " zeroCount=" << zeroAreaCount << "/" << out.voxelData.size() << std::endl;

    f.close();

    std::cout << ", solidVoxels=" << out.gridData.solidVoxelCount << std::endl;
    for (uint32_t i = 0; i <= out.maxDepth; i++)
        std::cout << "  Level " << i << ": " << out.nodeCounts[i] << " nodes" << std::endl;

    return true;
}

bool VoxelFileIO::readHeader(const std::filesystem::path& path, GridData& out)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open())
        return false;

    size_t fileSize = std::filesystem::file_size(path);
    size_t offset = 0;
    return tryRead(f, offset, sizeof(GridData), &out, fileSize);
}

std::vector<std::filesystem::path> VoxelFileIO::listFiles()
{
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    if (std::filesystem::exists(VoxelizationBase::ResourceFolder, ec))
    {
        for (std::filesystem::directory_iterator it(VoxelizationBase::ResourceFolder, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->is_regular_file(ec) && !ec)
                files.push_back(it->path());
        }
    }
    return files;
}

size_t VoxelFileIO::estimateDataSize(uint32_t depth, const std::vector<uint32_t>& nodeCounts)
{
    uint32_t levels = std::min<uint32_t>(depth + 1, (uint32_t)nodeCounts.size());
    size_t nodeCount = 0;
    for (uint32_t i = 0; i < levels; ++i)
        nodeCount += nodeCounts[i];

    return sizeof(GridData) + sizeof(uint32_t) + levels * sizeof(uint32_t)
           + nodeCount * (sizeof(OctreeNode) + sizeof(VoxelData));
}
