#ifndef SHATTERED_SPIRE_AUDIO_SOUND_H
#define SHATTERED_SPIRE_AUDIO_SOUND_H

#include <algorithm>
#include <cmath>
#include <string>
#include "cocos2d.h"
#include "base/CCScheduler.h"
#include "audio/include/AudioEngine.h"

// 轻量音频入口：BGM 用 AudioEngine 播放并在切换界面时交叉淡入淡出，
// 同时按界面设定不同的强度（主菜单柔和、地图中等、战斗强、Boss 最强）。
// 资源在 Resource/audio/ 下；音频缺失或初始化失败时静默跳过，不影响游戏逻辑。
namespace Sound
{
    using AudioEngine = cocos2d::experimental::AudioEngine;

    enum class Channel { Master, Music, Effects };

    inline const char* keyFor(Channel channel)
    {
        switch (channel)
        {
        case Channel::Music: return "volume_music";
        case Channel::Effects: return "volume_effects";
        default: return "volume_master";
        }
    }

    inline int clampPercent(int value) { return std::max(0, std::min(100, value)); }

    inline int& percent(Channel channel)
    {
        static int levels[] = {100, 100, 100};
        return levels[static_cast<int>(channel)];
    }

    inline float gainFor(Channel channel)
    {
        return percent(Channel::Master) * percent(channel) / 10000.0f;
    }

    struct FadeState
    {
        int activeId = AudioEngine::INVALID_AUDIO_ID;
        std::string activeKey;
        float activeFrom = 0.0f;
        float activeTarget = 0.0f;
        float activeVolume = 0.0f;
        float activeAge = 0.0f;
        float activeDuration = 0.01f;

        int outgoingId = AudioEngine::INVALID_AUDIO_ID;
        float outgoingFrom = 0.0f;
        float outgoingAge = 0.0f;
        float outgoingDuration = 0.01f;

        bool ticking = false;
    };

    inline FadeState& state()
    {
        static FadeState value;
        return value;
    }

    inline std::string audioPath(const std::string& key)
    {
        return "audio/" + key + ".ogg";
    }

    inline float smoothCurve(float t)
    {
        t = std::max(0.0f, std::min(1.0f, t));
        return t * t * (3.0f - 2.0f * t);
    }

    // Fade values stay independent of the user's volume, including while muted.
    inline void setPercent(Channel channel, int value)
    {
        percent(channel) = clampPercent(value);
        if (channel == Channel::Effects) return;
        const auto& s = state();
        const float gain = gainFor(Channel::Music);
        if (s.activeId != AudioEngine::INVALID_AUDIO_ID)
            AudioEngine::setVolume(s.activeId, s.activeVolume * gain);
        if (s.outgoingId != AudioEngine::INVALID_AUDIO_ID)
        {
            const float p = smoothCurve(s.outgoingAge / s.outgoingDuration);
            AudioEngine::setVolume(s.outgoingId, s.outgoingFrom * (1.0f - p) * gain);
        }
    }

    inline void savePercent(Channel channel)
    {
        auto prefs = cocos2d::UserDefault::getInstance();
        prefs->setIntegerForKey(keyFor(channel), percent(channel));
        prefs->flush();
    }

    inline void preload()
    {
        for (auto channel : {Channel::Master, Channel::Music, Channel::Effects})
            percent(channel) = clampPercent(cocos2d::UserDefault::getInstance()->getIntegerForKey(keyFor(channel), 100));
        if (!AudioEngine::lazyInit()) return;
        const char* bgms[] = { "bgm_menu", "bgm_map", "bgm_battle", "bgm_boss" };
        for (const char* key : bgms) AudioEngine::preload(audioPath(key));
        const char* effects[] = { "click", "card", "hit", "hurt", "buff", "debuff", "heal", "turn", "victory", "defeat" };
        for (const char* key : effects) AudioEngine::preload(audioPath(key));
    }

    inline float defaultLevel(const std::string& key)
    {
        if (key == "bgm_menu")   return 0.60f;
        if (key == "bgm_map")    return 0.68f;
        if (key == "bgm_battle") return 0.82f;
        if (key == "bgm_boss")   return 0.95f;
        return 0.70f;
    }

    inline void tick(float delta);

    inline void ensureTick()
    {
        FadeState& s = state();
        if (s.ticking) return;
        s.ticking = true;
        cocos2d::Director::getInstance()->getScheduler()->schedule(
            [](float dt) { tick(dt); }, &s, 0.016f, false, "shattered_spire_bgm_fade");
    }

    inline void stopTick()
    {
        FadeState& s = state();
        if (!s.ticking) return;
        s.ticking = false;
        cocos2d::Director::getInstance()->getScheduler()->unschedule(
            "shattered_spire_bgm_fade", &s);
    }

    // 每帧推进淡入/淡出；音量变化走 AudioEngine::setVolume（Win32 OpenAL / Android 都支持）。
    inline void tick(float delta)
    {
        FadeState& s = state();
        bool stillFading = false;

        if (s.activeId != AudioEngine::INVALID_AUDIO_ID && s.activeAge < s.activeDuration)
        {
            s.activeAge = std::min(s.activeDuration, s.activeAge + delta);
            const float p = smoothCurve(s.activeAge / s.activeDuration);
            s.activeVolume = s.activeFrom + (s.activeTarget - s.activeFrom) * p;
            AudioEngine::setVolume(s.activeId, s.activeVolume * gainFor(Channel::Music));
            if (s.activeAge < s.activeDuration) stillFading = true;
        }

        if (s.outgoingId != AudioEngine::INVALID_AUDIO_ID)
        {
            s.outgoingAge = std::min(s.outgoingDuration, s.outgoingAge + delta);
            const float p = smoothCurve(s.outgoingAge / s.outgoingDuration);
            const float volume = s.outgoingFrom * (1.0f - p);
            AudioEngine::setVolume(s.outgoingId, volume * gainFor(Channel::Music));
            if (s.outgoingAge >= s.outgoingDuration)
            {
                AudioEngine::stop(s.outgoingId);
                s.outgoingId = AudioEngine::INVALID_AUDIO_ID;
            }
            else
            {
                stillFading = true;
            }
        }

        if (!stillFading) stopTick();
    }

    // level < 0 时使用该曲目的默认强度；同一首曲子可以在不同界面以不同强度平滑过渡。
    inline void playBgm(const std::string& key, float level = -1.0f)
    {
        FadeState& s = state();
        const float target = level >= 0.0f ? std::min(1.0f, level) : defaultLevel(key);

        if (s.activeKey == key && s.activeId != AudioEngine::INVALID_AUDIO_ID)
        {
            if (std::fabs(s.activeTarget - target) > 0.005f)
            {
                // 同一曲目只改强度：不重头播放，直接在当前音量上平滑过渡。
                s.activeFrom = s.activeVolume;
                s.activeTarget = target;
                s.activeAge = 0.0f;
                s.activeDuration = 0.40f;
                ensureTick();
            }
            return;
        }

        // 变强（如 地图→战斗）：旧曲快速退场、新曲慢慢推上来；
        // 变弱（如 战斗→奖励）：旧曲缓缓退去、新曲轻声进入。
        const bool goingUp = target >= s.activeTarget;
        if (s.outgoingId != AudioEngine::INVALID_AUDIO_ID)
        {
            AudioEngine::stop(s.outgoingId);
            s.outgoingId = AudioEngine::INVALID_AUDIO_ID;
        }
        if (s.activeId != AudioEngine::INVALID_AUDIO_ID)
        {
            s.outgoingId = s.activeId;
            s.outgoingFrom = s.activeVolume;
            s.outgoingAge = 0.0f;
            s.outgoingDuration = goingUp ? 0.45f : 0.85f;
        }

        s.activeKey = key;
        s.activeFrom = 0.0f;
        s.activeTarget = target;
        s.activeVolume = 0.0f;
        s.activeAge = 0.0f;
        s.activeDuration = goingUp ? 0.95f : 0.75f;
        s.activeId = AudioEngine::play2d(audioPath(key), true, 0.0f);
        if (s.activeId == AudioEngine::INVALID_AUDIO_ID)
        {
            s.activeKey.clear();
        }
        ensureTick();
    }

    inline void stopBgm()
    {
        FadeState& s = state();
        if (s.activeId != AudioEngine::INVALID_AUDIO_ID) AudioEngine::stop(s.activeId);
        if (s.outgoingId != AudioEngine::INVALID_AUDIO_ID) AudioEngine::stop(s.outgoingId);
        s.activeId = AudioEngine::INVALID_AUDIO_ID;
        s.outgoingId = AudioEngine::INVALID_AUDIO_ID;
        s.activeKey.clear();
        stopTick();
    }

    inline void sfx(const std::string& key, float gain = 1.0f)
    {
        const float level = std::max(0.0f, std::min(1.0f, gain)) * gainFor(Channel::Effects);
        if (level > 0.0f) AudioEngine::play2d(audioPath(key), false, level);
    }

    inline void pauseMusic()
    {
        AudioEngine::pauseAll();
    }

    inline void resumeMusic()
    {
        AudioEngine::resumeAll();
    }
}

#endif // SHATTERED_SPIRE_AUDIO_SOUND_H