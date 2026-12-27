#pragma once

#include "Audio/Sound.h"
#include "UI/Theme.h"

namespace VolumeControls
{
    inline void addSlider(cocos2d::Node* parent, Sound::Channel channel, const char* title, float y)
    {
        using namespace cocos2d;
        auto row = Node::create();
        row->setPosition(385, y);
        parent->addChild(row, 3);

        auto name = Theme::label(title, Theme::font(), 20);
        name->setAnchorPoint(Vec2(0, 0.5f));
        name->setPosition(-124, 0);
        name->setColor(Theme::text());
        row->addChild(name);

        auto value = Theme::label("", Theme::font(), 18);
        value->setAnchorPoint(Vec2(1, 0.5f));
        value->setPosition(312, 0);
        value->setColor(Theme::gold());
        row->addChild(value);

        auto track = DrawNode::create();
        row->addChild(track);
        const float width = 232.0f;
        auto paint = [track, value, channel, width]() {
            const int level = Sound::percent(channel);
            const float x = width * level / 100.0f;
            value->setString(std::to_string(level) + "%");
            track->clear();
            track->drawSegment(Vec2::ZERO, Vec2(width, 0), 4, Color4F(Color3B(78, 72, 89)));
            if (level > 0) track->drawSegment(Vec2::ZERO, Vec2(x, 0), 4, Color4F(Theme::gold()));
            track->drawSolidCircle(Vec2(x, 0), 10, 0, 28, Color4F(Theme::gold()));
            track->drawSolidCircle(Vec2(x, 0), 5, 0, 20, Color4F(Theme::panel()));
        };
        paint();

        auto change = [row, channel, paint, width](Touch* touch) {
            const float x = row->convertToNodeSpace(touch->getLocation()).x;
            const int level = Sound::clampPercent(static_cast<int>(std::round(x * 100 / width)));
            if (level == Sound::percent(channel)) return;
            Sound::setPercent(channel, level);
            paint();
        };
        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [row, change, width](Touch* touch, Event*) {
            // Hidden settings panels remain attached to the scene.
            for (Node* n = row; n; n = n->getParent())
                if (!n->isVisible()) return false;
            const auto p = row->convertToNodeSpace(touch->getLocation());
            if (p.x < -18 || p.x > width + 18 || std::abs(p.y) > 24) return false;
            change(touch);
            return true;
        };
        listener->onTouchMoved = [change](Touch* touch, Event*) { change(touch); };
        listener->onTouchEnded = [channel, change](Touch* touch, Event*) {
            change(touch);
            Sound::savePercent(channel);
            if (channel != Sound::Channel::Music) Sound::sfx("click");
        };
        listener->onTouchCancelled = [channel](Touch*, Event*) { Sound::savePercent(channel); };
        row->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, row);
    }

    inline void addTo(cocos2d::Node* parent)
    {
        addSlider(parent, Sound::Channel::Master, "总音量", 348);
        addSlider(parent, Sound::Channel::Music, "背景音乐", 292);
        addSlider(parent, Sound::Channel::Effects, "游戏音效", 236);
    }
}
