#ifndef RUN_SAVE_H
#define RUN_SAVE_H

#include <string>

struct RunState;

namespace RunSave {

constexpr int kFormatVersion = 1;

// 将整局状态序列化为格式化的可读 JSON 字符串（PrettyWriter）
std::string serialize(const RunState& run);

// 从 JSON 字符串还原整局状态；若格式非法、字段越界或地图路径校验不通过，保持 outRun 原样不变并返回 false
bool deserialize(const std::string& jsonText, RunState& outRun, std::string* outError = nullptr);

} // namespace RunSave

#endif // RUN_SAVE_H
