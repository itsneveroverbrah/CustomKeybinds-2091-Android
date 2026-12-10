
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/GJDropDownLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/StartPosObject.hpp>
#include <Geode/modify/UILayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/SimpleAxisLayout.hpp>
#include <Geode/utils/cocos.hpp>

using namespace geode::prelude;

static void addBindSprites(CCNodeRGBA* target, const char* action) {
    if (!target) return;
    target->removeAllChildren();

    auto bindContainer = CCNode::create();
    bool first = true;

    for (auto& bind : Mod::get()->getSettingValue<std::vector<Keybind>>(action)) {
        if (!first) {
            auto separator = CCLabelBMFont::create("/", "bigFont.fnt");
            separator->setScale(.8f);
            separator->setOpacity(target->getOpacity());
            bindContainer->addChild(separator);
        }
        first = false;

        auto label = bind.createNode();
        if (auto text = typeinfo_cast<CCLabelBMFont*>(label)) {
            text->setFntFile("bigFont.fnt");
        }
        label->setScale(.8f);
        if (auto rgba = typeinfo_cast<CCRGBAProtocol*>(label)) {
            rgba->setOpacity(target->getOpacity());
        }
        bindContainer->addChild(label);
    }

    bindContainer->setID("binds"_spr);
    bindContainer->setContentSize({target->getScaledContentWidth(), 40.f});
    bindContainer->setLayout(SimpleRowLayout::create()->setMainAxisScaling(AxisScaling::ScaleDown));
    bindContainer->setAnchorPoint({.5f, .5f});
    bindContainer->setPosition(target->getContentWidth() / 2, -1.f);
    target->addChild(bindContainer);
}

// StartPos değiştirme: 0 = normal başlangıç, 1..count = StartPos nesneleri.
static bool switchStartPos(PlayLayer* playLayer, int direction) {
    if (!playLayer || !playLayer->m_startPosObjects)
        return false;

    auto count = static_cast<int>(playLayer->m_startPosObjects->count());

    if (count <= 0)
        return false;

    int currentIndex = 0;

    for (int i = 0; i < count; i++) {
        if (playLayer->m_startPosObjects->objectAtIndex(i) == playLayer->m_startPosObject) {
            currentIndex = i + 1;
            break;
        }
    }

    int nextIndex = currentIndex + direction;

    if (nextIndex < 0)
        nextIndex = count;
    else if (nextIndex > count)
        nextIndex = 0;

    auto selected = nextIndex > 0
        ? static_cast<StartPosObject*>(playLayer->m_startPosObjects->objectAtIndex(nextIndex - 1))
        : nullptr;

    // GD 2.2091 binding'lerinde setStartPosObject bulunmadığı için doğrudan alanı güncelliyoruz.
    playLayer->m_startPosObject = selected;
    playLayer->m_isTestMode = nextIndex != 0;

    if (playLayer->m_isPracticeMode)
        playLayer->resetLevelFromStart();
    else
        playLayer->resetLevel();

    playLayer->startMusic();
    playLayer->updateTestModeLabel();

    return true;
}

struct $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "unpause-level"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (repeat || !down) return ListenerResult::Propagate;

                auto active = CCDirector::sharedDirector()->getRunningScene();
                if (active && active->getChildByType<FLAlertLayer>(0))
                    return ListenerResult::Propagate;

                this->onResume(nullptr);
                return ListenerResult::Stop;
            }
        );

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "exit-level"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!repeat && down) {
                    this->onQuit(nullptr);
                    return ListenerResult::Stop;
                }
                return ListenerResult::Propagate;
            }
        );

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "practice-level"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!repeat && down) {
                    if (PlayLayer::get() && PlayLayer::get()->m_isPracticeMode)
                        this->onNormalMode(nullptr);
                    else
                        this->onPracticeMode(nullptr);

                    return ListenerResult::Stop;
                }
                return ListenerResult::Propagate;
            }
        );
    }
};

struct $modify(UILayer) {
    bool isPaused() {
        return !this->isCurrentPlayLayer()
            || PlayLayer::get()->getParent()->getChildByType<PauseLayer>(0) != nullptr
            || PlayLayer::get()->getChildByType<GJDropDownLayer>(0) != nullptr;
    }

    bool isEditorPlaytest() {
        auto lel = LevelEditorLayer::get();
        if (!lel) return false;
        return lel->m_playbackMode == PlaybackMode::Playing;
    }

    bool isCurrentPlayLayer() {
        auto playLayer = CCScene::get()->getChildByType<PlayLayer>(0);
        return playLayer && playLayer == PlayLayer::get()
            && playLayer->getChildByType<UILayer>(0) == this;
    }

    void pressKeyFallthrough(enumKeyCodes key, bool down, double timestamp) {
        auto dispatcher = CCDirector::get()->getKeyboardDispatcher();
        pressKeyFallthrough(
            key, down,
            dispatcher->getShiftKeyPressed(),
            dispatcher->getControlKeyPressed(),
            dispatcher->getAltKeyPressed(),
            dispatcher->getCommandKeyPressed(),
            timestamp
        );
    }

    void pressKeyFallthrough(
        enumKeyCodes key, bool down,
        bool shift, bool ctrl, bool alt, bool cmd,
        double timestamp
    ) {
        if (this->isPaused()) return;

        auto GM = GameManager::sharedState();
        auto quickKeys = GM->getGameVariable("0163");
        GM->setGameVariable("0163", true);

        auto dispatcher = CCDirector::get()->getKeyboardDispatcher();

        auto oShift = dispatcher->getShiftKeyPressed();
        auto oCtrl = dispatcher->getControlKeyPressed();
        auto oAlt = dispatcher->getAltKeyPressed();
        auto oCmd = dispatcher->getCommandKeyPressed();

        dispatcher->updateModifierKeys(shift, ctrl, alt, cmd);

        if (down) this->keyDown(key, timestamp);
        else this->keyUp(key, timestamp);

        dispatcher->updateModifierKeys(oShift, oCtrl, oAlt, oCmd);
        GM->setGameVariable("0163", quickKeys);
    }

    bool init(GJBaseGameLayer* layer) {
        if (!UILayer::init(layer)) return false;

        geode::Loader::get()->queueInMainThread([this, self = Ref(this)] {
            this->defineKeybind("jump-p1", [this](bool down, bool repeat, double timestamp) {
                if (repeat || (this->isPaused() && !this->isEditorPlaytest()))
                    return ListenerResult::Propagate;

                GJBaseGameLayer::get()->queueButton(1, down, false, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("jump-p2", [this](bool down, bool repeat, double timestamp) {
                if (repeat || (this->isPaused() && !this->isEditorPlaytest()))
                    return ListenerResult::Propagate;

                GJBaseGameLayer::get()->queueButton(1, down, true, timestamp);
                return ListenerResult::Stop;
            });

            if (!PlayLayer::get()) return;

            // StartPos previous
            this->defineKeybind("start-pos-previous", [](bool down, bool repeat, double) {
                if (!down || repeat)
                    return ListenerResult::Propagate;

                auto playLayer = PlayLayer::get();

                if (!switchStartPos(playLayer, -1))
                    return ListenerResult::Propagate;

                return ListenerResult::Stop;
            });

            // StartPos next
            this->defineKeybind("start-pos-next", [](bool down, bool repeat, double) {
                if (!down || repeat)
                    return ListenerResult::Propagate;

                auto playLayer = PlayLayer::get();

                if (!switchStartPos(playLayer, 1))
                    return ListenerResult::Propagate;

                return ListenerResult::Stop;
            });

            this->defineKeybind("place-checkpoint", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused()) return ListenerResult::Propagate;
                this->pressKeyFallthrough(KEY_Z, down, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("delete-checkpoint", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused()) return ListenerResult::Propagate;
                this->pressKeyFallthrough(KEY_X, down, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("pause-level", [this](bool down, bool repeat, double) {
                if (!repeat && down && this->isCurrentPlayLayer() && !this->isPaused()) {
                    PlayLayer::get()->pauseGame(true);
                    return ListenerResult::Stop;
                }
                return ListenerResult::Propagate;
            });

            this->defineKeybind("restart-level", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused() || !this->isCurrentPlayLayer())
                    return ListenerResult::Propagate;

                this->pressKeyFallthrough(KEY_R, down, false, false, false, false, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("full-restart-level", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused() || !this->isCurrentPlayLayer())
                    return ListenerResult::Propagate;

                this->pressKeyFallthrough(KEY_R, down, false, true, false, false, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("move-left-p1", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused()) return ListenerResult::Propagate;
                this->pressKeyFallthrough(KEY_A, down, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("move-right-p1", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused()) return ListenerResult::Propagate;
                this->pressKeyFallthrough(KEY_D, down, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("move-left-p2", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused()) return ListenerResult::Propagate;
                this->pressKeyFallthrough(KEY_Left, down, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("move-right-p2", [this](bool down, bool repeat, double timestamp) {
                if (repeat || this->isPaused()) return ListenerResult::Propagate;
                this->pressKeyFallthrough(KEY_Right, down, timestamp);
                return ListenerResult::Stop;
            });

            this->defineKeybind("toggle-hitboxes", [this](bool down, bool repeat, double timestamp) {
                if (!repeat && down && this->isCurrentPlayLayer() && !this->isPaused()) {
                    this->pressKeyFallthrough(KEY_P, down, timestamp);
                    return ListenerResult::Stop;
                }
                return ListenerResult::Propagate;
            });

            if (auto menu = this->getChildByID("checkpoint-menu")) {
                if (auto add = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("add-checkpoint-button"))) {
                    addBindSprites(typeinfo_cast<CCNodeRGBA*>(add->getNormalImage()), "place-checkpoint");
                }
                if (auto rem = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("remove-checkpoint-button"))) {
                    addBindSprites(typeinfo_cast<CCNodeRGBA*>(rem->getNormalImage()), "delete-checkpoint");
                }
            }
        });

        return true;
    }

    void defineKeybind(std::string id, CopyableFunction<bool(bool, bool, double)> callback) {
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), std::move(id)),
            [callback = std::move(callback)](
                Keybind const&, bool down, bool repeat, double timestamp
            ) {
                return callback(down, repeat, timestamp);
            }
        );
    }
};
