#ifndef RUN_SAVE_H
#define RUN_SAVE_H

#include <string>

struct RunState;

namespace RunSave {

// V2 保存章节号，V1 按第一章读取。
constexpr int kFormatVersion = 2;

// 将整局状态序列化为格式化的可读 JSON 字符串（PrettyWriter）
std::string serialize(const RunState& run);

// 从 JSON 字符串还原整局状态；若格式非法、字段越界或地图路径校验不通过，保持 outRun 原样不变并返回 false
bool deserialize(const std::string& jsonText, RunState& outRun, std::string* outError = nullptr);

// 默认存档位于 FileUtils 的可写目录下，文件名为 run_save.json。
std::string defaultSavePath();

// 检查指定存档是否存在。下列接口的 path 为空时均使用默认路径。
bool hasSaveFile(const std::string& path = "");

// 先写入同目录的 .tmp 文件，确认写入完整后再替换正式存档。
bool saveToFile(const RunState& run, const std::string& path = "", std::string* outError = nullptr);

// 可选的会话校验在同步卡牌编号前执行。任一步失败都保留 outRun 和全局发牌编号。
using SaveValidator = bool (*)(const RunState&, std::string* outError);
bool loadFromFile(RunState& outRun, const std::string& path = "", std::string* outError = nullptr,
                  SaveValidator validate = nullptr);

// 尝试清理残留的 .tmp 文件，正式存档已不存在也视为删除成功。
bool deleteSaveFile(const std::string& path = "");

} // namespace RunSave

#endif // RUN_SAVE_H
