#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <cmath>
#include <map>
#include <set>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

/**
 * Enum to categorize objects based on their hitbox types as requested.
 */
enum class HitboxCategory { None, Solid, Deadly, Forceful };

/**
 * Classifies a GameObject into a HitboxCategory.
 */
HitboxCategory getHitboxCategory(GameObject *obj) {
  if (!obj)
    return HitboxCategory::None;

  // We use the GameObjectType enum to classify objects.
  GameObjectType type = obj->m_objectType;
  switch (type) {
  case GameObjectType::Solid:
  case GameObjectType::Slope:
  case GameObjectType::Breakable:
    return HitboxCategory::Solid;
  case GameObjectType::Hazard:
  case GameObjectType::AnimatedHazard:
    return HitboxCategory::Deadly;
  case GameObjectType::InverseGravityPortal:
  case GameObjectType::NormalGravityPortal:
  case GameObjectType::ShipPortal:
  case GameObjectType::CubePortal:
  case GameObjectType::BallPortal:
  case GameObjectType::UfoPortal:
  case GameObjectType::WavePortal:
  case GameObjectType::RobotPortal:
  case GameObjectType::SpiderPortal:
  case GameObjectType::SwingPortal:
  case GameObjectType::GravityTogglePortal:
  case GameObjectType::TeleportPortal:
  case GameObjectType::NormalMirrorPortal:
  case GameObjectType::InverseMirrorPortal:
  case GameObjectType::RegularSizePortal:
  case GameObjectType::MiniSizePortal:
  case GameObjectType::DualPortal:
  case GameObjectType::SoloPortal:
  case GameObjectType::YellowJumpPad:
  case GameObjectType::PinkJumpPad:
  case GameObjectType::RedJumpPad:
  case GameObjectType::GravityPad:
  case GameObjectType::SpiderPad:
  case GameObjectType::YellowJumpRing:
  case GameObjectType::PinkJumpRing:
  case GameObjectType::RedJumpRing:
  case GameObjectType::GravityRing:
  case GameObjectType::GreenRing:
  case GameObjectType::DashRing:
  case GameObjectType::GravityDashRing:
  case GameObjectType::CustomRing:
  case GameObjectType::SpiderOrb:
  case GameObjectType::TeleportOrb:
    return HitboxCategory::Forceful;
  default:
    return HitboxCategory::None;
  }
}

/**
 * Breadth-First Search to find all connected objects in the same structure.
 */
std::set<GameObject *> findStructure(GameObject *startObj) {
  std::set<GameObject *> structure;
  if (!startObj)
    return structure;

  auto editorLayer = LevelEditorLayer::get();
  if (!editorLayer)
    return structure;

  auto objects = editorLayer->m_objects;
  if (!objects || objects->count() == 0)
    return structure;

  // Determine the seed category to define the "Skeleton".
  HitboxCategory seedCategory = getHitboxCategory(startObj);

  std::vector<GameObject *> queue;
  queue.push_back(startObj);
  structure.insert(startObj);

  size_t head = 0;
  while (head < queue.size()) {
    GameObject *current = queue[head++];
    // Fetch proximity settings once per BFS iteration.
    float baseThreshold =
        Mod::get()->getSettingValue<double>("proximity-threshold");
    float hazardBonus =
        Mod::get()->getSettingValue<double>("hazard-proximity-bonus");
    bool currentIsDeadly =
        (getHitboxCategory(current) == HitboxCategory::Deadly);

    for (int i = 0; i < objects->count(); ++i) {
      auto obj = static_cast<GameObject *>(objects->objectAtIndex(i));

      if (structure.find(obj) != structure.end())
        continue;

      // Rule 0: Skip triggers completely, or different objects if
      // enforce-same-object is enabled
      if (obj->m_isTrigger ||
          (Mod::get()->getSettingValue<bool>("enforce-same-object") &&
           obj->m_objectID != startObj->m_objectID))
        continue;

      // Connectivity Rule 1: Global Z-Layer Restriction.
      auto getVirtualLayer = [](int z) -> int {
        if (z < -1)
          return (z + 5) / 2;
        if (z == -1 || z == 0)
          return 2;
        return (z - 1) / 2 + 3;
      };

      int seedV = getVirtualLayer(static_cast<int>(startObj->m_zLayer));
      int objV = getVirtualLayer(static_cast<int>(obj->m_zLayer));

      int above = Mod::get()->getSettingValue<int64_t>("z-layer-above");
      int below = Mod::get()->getSettingValue<int64_t>("z-layer-below");

      if (objV < seedV - below || objV > seedV + above)
        continue;

      // Connectivity Rule 2: Physical Proximity.
      // Per-pair threshold: add hazard bonus for each hazard in the pair.
      float pairThreshold = baseThreshold;
      if (currentIsDeadly)
        pairThreshold += hazardBonus;
      if (getHitboxCategory(obj) == HitboxCategory::Deadly)
        pairThreshold += hazardBonus;

      CCRect expandedRect = current->getObjectRect();
      expandedRect.origin.x -= pairThreshold;
      expandedRect.origin.y -= pairThreshold;
      expandedRect.size.width += pairThreshold * 2;
      expandedRect.size.height += pairThreshold * 2;

      if (expandedRect.intersectsRect(obj->getObjectRect())) {
        bool isSkeleton = false;
        // Narrow phase: If either is rotated, axis-aligned boxes are poor
        // proxies. Use OBBs for precise intersection.
        if (current->getRotation() != 0.0f || obj->getRotation() != 0.0f) {
          auto obbA = current->getOrientedBox();
          auto obbB = obj->getOrientedBox();
          if (obbA && obbB && !obbA->overlaps(obbB))
            continue;
        }

        // --- Skeleton Expansion Rule (Refined) ---

        // 1. Basic Parity (Category + Hitbox State)
        auto hasHitbox = [](GameObject *o) {
          bool typeHasHitbox = (o->m_objectType != GameObjectType::Decoration &&
                                o->m_objectType != GameObjectType::Modifier);
          return typeHasHitbox && !o->m_isNoTouch && !o->m_isPassable;
        };

        HitboxCategory objCategory = getHitboxCategory(obj);
        bool categoryMatch = (objCategory == seedCategory);

        if (!categoryMatch &&
            Mod::get()->getSettingValue<bool>("include-spikes-on-blocks")) {
          if ((seedCategory == HitboxCategory::Solid &&
               objCategory == HitboxCategory::Deadly) ||
              (seedCategory == HitboxCategory::Deadly &&
               objCategory == HitboxCategory::Solid)) {
            categoryMatch = true;
          }
        }

        if (!categoryMatch || hasHitbox(obj) != hasHitbox(startObj)) {
          if (!Mod::get()->getSettingValue<bool>("no-leaves")) {
            structure.insert(obj);
          }
          continue;
        }

        // 2. Structural Affinity (Superior Components vs Details)
        // Build tab mapping if not already done for this search.
        static std::map<int, int> idToTab;
        static int lastSearchID = -1;
        if (lastSearchID != startObj->m_uniqueID) {
          idToTab.clear();
          if (auto ui = EditorUI::get()) {
            if (auto bars = ui->m_createButtonBars) {
              for (int i = 0; i < bars->count(); ++i) {
                auto bar = static_cast<EditButtonBar *>(bars->objectAtIndex(i));
                if (!bar || !bar->m_buttonArray) {
                  if (!Mod::get()->getSettingValue<bool>("no-leaves")) {
                    structure.insert(obj);
                  }
                  continue;
                }
                for (int j = 0; j < bar->m_buttonArray->count(); ++j) {
                  auto item = static_cast<CreateMenuItem *>(
                      bar->m_buttonArray->objectAtIndex(j));
                  if (item) {
                    idToTab[item->m_objectID] = bar->m_tabIndex;
                  }
                }
              }
            }
          }
          lastSearchID = startObj->m_uniqueID;
        }

        auto isSuperior = [&](int id) {
          if (idToTab.find(id) == idToTab.end())
            return false;
          int tab = idToTab[id];
          if (tab < 0 || tab >= 12)
            return false;

          std::string settingName = "superior-tab-" + std::to_string(tab + 1);
          return Mod::get()->getSettingValue<bool>(settingName);
        };

        bool seedSuperior = isSuperior(startObj->m_objectID);
        bool objSuperior = isSuperior(obj->m_objectID);

        // 'Enforce Same Object' override: always require identical ObjectID.
        if (Mod::get()->getSettingValue<bool>("enforce-same-object")) {
          if (obj->m_objectID == startObj->m_objectID) {
            isSkeleton = true;
          }
        } else if (seedSuperior) {
          // If seed is superior, expand through other superior components.
          if (objSuperior) {
            isSkeleton = true;
          }
        } else {
          // If seed is NOT superior, only expand to identical objects.
          if (obj->m_objectID == startObj->m_objectID) {
            isSkeleton = true;
          }
        }

        if (isSkeleton) {
          queue.push_back(obj);
          structure.insert(obj);
        } else if (!Mod::get()->getSettingValue<bool>("no-leaves")) {
          // If no-leaves is enabled, don't add non-skeleton objects to the
          // queue.
          structure.insert(obj);
        }
      }
    }
  }

  return structure;
}

// Global flag to prevent recursive selection cycles.
bool g_isSelectingStructure = false;

class StructureSettingsPopup : public geode::Popup {
protected:
  int m_page = 0;
  cocos2d::CCLayer *m_pages[2];
  cocos2d::CCLabelBMFont *m_pageIndicator;

  bool init() override {
    if (!Popup::init(320.f, 260.f))
      return false;

    this->setTitle("Structure Selector Settings");

    // Navigation Menu
    auto navMenu = cocos2d::CCMenu::create();
    navMenu->setPosition({0, 0});
    m_mainLayer->addChild(navMenu);

    auto leftSpr =
        cocos2d::CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    auto leftBtn = CCMenuItemSpriteExtra::create(
        leftSpr, this, menu_selector(StructureSettingsPopup::onPrevPage));
    leftBtn->setPosition({25, 130});
    navMenu->addChild(leftBtn);

    auto rightSpr =
        cocos2d::CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    rightSpr->setFlipX(true);
    auto rightBtn = CCMenuItemSpriteExtra::create(
        rightSpr, this, menu_selector(StructureSettingsPopup::onNextPage));
    rightBtn->setPosition({295, 130});
    navMenu->addChild(rightBtn);

    m_pageIndicator = cocos2d::CCLabelBMFont::create("1/2", "goldFont.fnt");
    m_pageIndicator->setScale(0.5f);
    m_pageIndicator->setPosition({160, 20});
    m_mainLayer->addChild(m_pageIndicator);

    for (int i = 0; i < 2; ++i) {
      m_pages[i] = cocos2d::CCLayer::create();
      m_mainLayer->addChild(m_pages[i]);
      m_pages[i]->setVisible(i == 0);
    }

    setupPage1();
    setupPage2();

    return true;
  }

  void setupPage1() {
    auto page = m_pages[0];
    auto scroll = geode::ScrollLayer::create({240.f, 160.f});
    scroll->setPosition({40, 45});
    page->addChild(scroll);

    auto content = cocos2d::CCLayer::create();
    float y = 0;

    auto addToggle = [&](const char *name, const char *setting) {
      auto menu = cocos2d::CCMenu::create();
      menu->setPosition({0, y - 10});
      auto label = cocos2d::CCLabelBMFont::create(name, "bigFont.fnt");
      label->setScale(0.3f);
      label->setAnchorPoint({0, 0.5f});
      menu->addChild(label);

      auto sprOn =
          cocos2d::CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
      auto sprOff =
          cocos2d::CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
      auto toggle = CCMenuItemToggler::create(
          sprOff, sprOn, this, menu_selector(StructureSettingsPopup::onToggle));
      toggle->setID(setting);
      toggle->toggle(geode::Mod::get()->getSettingValue<bool>(setting));
      toggle->setScale(0.5f);
      toggle->setPosition({220, 0});
      menu->addChild(toggle);
      content->addChild(menu);
      y -= 20;
    };

    addToggle("On", "auto-structure-select");
    addToggle("Include Spikes", "include-spikes-on-blocks");
    addToggle("Same Object", "enforce-same-object");
    addToggle("No Leaves", "no-leaves");

    // Proximity Control
    auto menu = cocos2d::CCMenu::create();
    menu->setPosition({0, y - 13});

    auto label = cocos2d::CCLabelBMFont::create("Proximity", "bigFont.fnt");
    label->setScale(0.3f);
    label->setAnchorPoint({0, 0.5f});
    menu->addChild(label);

    auto minusSpr =
        cocos2d::CCSprite::createWithSpriteFrameName("edit_leftBtn_001.png");
    minusSpr->setScale(0.6f);
    auto minusBtn = CCMenuItemSpriteExtra::create(
        minusSpr, this,
        menu_selector(StructureSettingsPopup::onDecrementProximity));
    minusBtn->setPosition({170, 0});
    menu->addChild(minusBtn);

    auto val =
        geode::Mod::get()->getSettingValue<double>("proximity-threshold");
    char buffer[16];
    sprintf(buffer, "%.1f", val);
    auto valLabel = cocos2d::CCLabelBMFont::create(buffer, "bigFont.fnt");
    valLabel->setScale(0.4f);
    valLabel->setPosition({200, 0});
    valLabel->setID("proximity-threshold-val");
    menu->addChild(valLabel);

    auto plusSpr =
        cocos2d::CCSprite::createWithSpriteFrameName("edit_rightBtn_001.png");
    plusSpr->setScale(0.6f);
    auto plusBtn = CCMenuItemSpriteExtra::create(
        plusSpr, this,
        menu_selector(StructureSettingsPopup::onIncrementProximity));
    plusBtn->setPosition({230, 0});
    menu->addChild(plusBtn);

    content->addChild(menu);
    y -= 20;

    // Hazard Proximity Bonus Control
    auto hmenu = cocos2d::CCMenu::create();
    hmenu->setPosition({0, y - 13});

    auto hlabel = cocos2d::CCLabelBMFont::create("Hazard Prox", "bigFont.fnt");
    hlabel->setScale(0.3f);
    hlabel->setAnchorPoint({0, 0.5f});
    hmenu->addChild(hlabel);

    auto hMinusSpr =
        cocos2d::CCSprite::createWithSpriteFrameName("edit_leftBtn_001.png");
    hMinusSpr->setScale(0.6f);
    auto hMinusBtn = CCMenuItemSpriteExtra::create(
        hMinusSpr, this,
        menu_selector(StructureSettingsPopup::onDecrementHazardProximity));
    hMinusBtn->setPosition({170, 0});
    hmenu->addChild(hMinusBtn);

    auto hval =
        geode::Mod::get()->getSettingValue<double>("hazard-proximity-bonus");
    char hbuffer[16];
    sprintf(hbuffer, "%.1f", hval);
    auto hvalLabel = cocos2d::CCLabelBMFont::create(hbuffer, "bigFont.fnt");
    hvalLabel->setScale(0.4f);
    hvalLabel->setPosition({200, 0});
    hvalLabel->setID("hazard-proximity-bonus-val");
    hmenu->addChild(hvalLabel);

    auto hPlusSpr =
        cocos2d::CCSprite::createWithSpriteFrameName("edit_rightBtn_001.png");
    hPlusSpr->setScale(0.6f);
    auto hPlusBtn = CCMenuItemSpriteExtra::create(
        hPlusSpr, this,
        menu_selector(StructureSettingsPopup::onIncrementHazardProximity));
    hPlusBtn->setPosition({230, 0});
    hmenu->addChild(hPlusBtn);

    content->addChild(hmenu);
    y -= 20;

    auto addStepCounter = [&](const char *name, const char *setting) {
      auto menu = cocos2d::CCMenu::create();
      menu->setPosition({0, y - 10});
      auto label = cocos2d::CCLabelBMFont::create(name, "bigFont.fnt");
      label->setScale(0.3f);
      label->setAnchorPoint({0, 0.5f});
      menu->addChild(label);

      auto minusSpr =
          cocos2d::CCSprite::createWithSpriteFrameName("edit_leftBtn_001.png");
      minusSpr->setScale(0.6f);
      auto minusBtn = CCMenuItemSpriteExtra::create(
          minusSpr, this, menu_selector(StructureSettingsPopup::onDecrement));
      minusBtn->setID(setting);
      minusBtn->setPosition({170, 0});
      menu->addChild(minusBtn);

      auto val = geode::Mod::get()->getSettingValue<int64_t>(setting);
      auto valLabel = cocos2d::CCLabelBMFont::create(
          std::to_string(val).c_str(), "bigFont.fnt");
      valLabel->setScale(0.4f);
      valLabel->setPosition({200, 0});
      valLabel->setID(std::string(setting) + "-val");
      menu->addChild(valLabel);

      auto plusSpr =
          cocos2d::CCSprite::createWithSpriteFrameName("edit_rightBtn_001.png");
      plusSpr->setScale(0.6f);
      auto plusBtn = CCMenuItemSpriteExtra::create(
          plusSpr, this, menu_selector(StructureSettingsPopup::onIncrement));
      plusBtn->setID(setting);
      plusBtn->setPosition({230, 0});
      menu->addChild(plusBtn);

      content->addChild(menu);
      y -= 20;
    };

    addStepCounter("Z-Layer Above", "z-layer-above");
    addStepCounter("Z-Layer Below", "z-layer-below");

    content->setContentSize({240.f, -y});
    if (auto children = content->getChildren()) {
      for (int i = 0; i < children->count(); ++i) {
        auto child = static_cast<cocos2d::CCNode *>(children->objectAtIndex(i));
        child->setPositionY(child->getPositionY() - y);
      }
    }
    scroll->m_contentLayer->addChild(content);
    scroll->moveToTop();
  }

  void setupPage2() {
    auto page = m_pages[1];

    auto heading = cocos2d::CCLabelBMFont::create("Prioritise Connections",
                                                  "goldFont.fnt");
    heading->setScale(0.6f);
    heading->setPosition({160, 215});
    page->addChild(heading);

    auto menu = cocos2d::CCMenu::create();
    menu->setPosition({160, 115});
    page->addChild(menu);

    const char *tabNames[] = {"Blocks",    "Outlines",     "Slopes",
                              "Spikes",    "3D Lines",     "Modifiers",
                              "Animated",  "Pixel Blocks", "Collectables",
                              "Particles", "Glow",         "Saws/Air Deco"};

    for (int i = 0; i < 12; ++i) {
      int row = i / 3;
      int col = i % 3;
      float x = (col - 1) * 90.f;
      float y = (1.5f - row) * 45.f;

      std::string setting = "superior-tab-" + std::to_string(i + 1);

      auto sprOn =
          cocos2d::CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
      auto sprOff =
          cocos2d::CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
      auto toggle = CCMenuItemToggler::create(
          sprOff, sprOn, this, menu_selector(StructureSettingsPopup::onToggle));
      toggle->setID(setting);
      toggle->toggle(geode::Mod::get()->getSettingValue<bool>(setting));
      toggle->setScale(0.5f);
      toggle->setPosition({x, y});
      menu->addChild(toggle);

      std::string labelText = std::to_string(i + 1) + " - " + tabNames[i];
      auto label =
          cocos2d::CCLabelBMFont::create(labelText.c_str(), "bigFont.fnt");
      label->setScale(0.2f); // Slightly smaller to fit "12 - Custom" etc.
      label->setPosition({x, y - 18.f});
      menu->addChild(label);
    }
  }

  void onNextPage(cocos2d::CCObject *) {
    m_pages[m_page]->setVisible(false);
    m_page = (m_page + 1) % 2;
    m_pages[m_page]->setVisible(true);
    updatePageIndicator();
  }

  void onPrevPage(cocos2d::CCObject *) {
    m_pages[m_page]->setVisible(false);
    m_page = (m_page + 1) % 2; // +1 % 2 works for -1 too if using just 2 pages
    m_pages[m_page]->setVisible(true);
    updatePageIndicator();
  }

  void updatePageIndicator() {
    m_pageIndicator->setString((std::to_string(m_page + 1) + "/2").c_str());
  }

  void onToggle(cocos2d::CCObject *sender) {
    auto toggle = static_cast<CCMenuItemToggler *>(sender);
    std::string setting = toggle->getID();
    geode::Mod::get()->setSettingValue(setting, !toggle->isToggled());
  }

  void onIncrementProximity(cocos2d::CCObject *sender) {
    double val =
        geode::Mod::get()->getSettingValue<double>("proximity-threshold");
    val += 0.1;
    geode::Mod::get()->setSettingValue("proximity-threshold", val);
    if (auto menu = static_cast<CCNode *>(sender)->getParent()) {
      if (auto label = static_cast<cocos2d::CCLabelBMFont *>(
              menu->getChildByID("proximity-threshold-val"))) {
        char buffer[16];
        sprintf(buffer, "%.1f", val);
        label->setString(buffer);
      }
    }
  }

  void onDecrementProximity(cocos2d::CCObject *sender) {
    double val =
        geode::Mod::get()->getSettingValue<double>("proximity-threshold");
    if (val >= 0.05) { // Ensure we don't go below 0 (using epsilon)
      val -= 0.1;
      if (val < 0.05)
        val = 0.0; // Snap to 0
      geode::Mod::get()->setSettingValue("proximity-threshold", val);
      if (auto menu = static_cast<CCNode *>(sender)->getParent()) {
        if (auto label = static_cast<cocos2d::CCLabelBMFont *>(
                menu->getChildByID("proximity-threshold-val"))) {
          char buffer[16];
          sprintf(buffer, "%.1f", val);
          label->setString(buffer);
        }
      }
    }
  }

  void onIncrement(cocos2d::CCObject *sender) {
    auto btn = static_cast<CCMenuItemSpriteExtra *>(sender);
    std::string setting = btn->getID();
    int64_t val = geode::Mod::get()->getSettingValue<int64_t>(setting);
    if (val < 10) {
      val++;
      geode::Mod::get()->setSettingValue(setting, val);
      if (auto menu = btn->getParent()) {
        if (auto label = static_cast<cocos2d::CCLabelBMFont *>(
                menu->getChildByID(setting + "-val"))) {
          label->setString(std::to_string(val).c_str());
        }
      }
    }
  }

  void onIncrementHazardProximity(cocos2d::CCObject *sender) {
    double val =
        geode::Mod::get()->getSettingValue<double>("hazard-proximity-bonus");
    val += 0.5;
    if (val > 20.0)
      val = 20.0;
    geode::Mod::get()->setSettingValue("hazard-proximity-bonus", val);
    if (auto menu = static_cast<CCNode *>(sender)->getParent()) {
      if (auto label = static_cast<cocos2d::CCLabelBMFont *>(
              menu->getChildByID("hazard-proximity-bonus-val"))) {
        char buffer[16];
        sprintf(buffer, "%.1f", val);
        label->setString(buffer);
      }
    }
  }

  void onDecrementHazardProximity(cocos2d::CCObject *sender) {
    double val =
        geode::Mod::get()->getSettingValue<double>("hazard-proximity-bonus");
    if (val >= 0.45) {
      val -= 0.5;
      if (val < 0.45)
        val = 0.0;
      geode::Mod::get()->setSettingValue("hazard-proximity-bonus", val);
      if (auto menu = static_cast<CCNode *>(sender)->getParent()) {
        if (auto label = static_cast<cocos2d::CCLabelBMFont *>(
                menu->getChildByID("hazard-proximity-bonus-val"))) {
          char buffer[16];
          sprintf(buffer, "%.1f", val);
          label->setString(buffer);
        }
      }
    }
  }

  void onDecrement(cocos2d::CCObject *sender) {
    auto btn = static_cast<CCMenuItemSpriteExtra *>(sender);
    std::string setting = btn->getID();
    int64_t val = geode::Mod::get()->getSettingValue<int64_t>(setting);
    if (val > 0) {
      val--;
      geode::Mod::get()->setSettingValue(setting, val);
      if (auto menu = btn->getParent()) {
        if (auto label = static_cast<cocos2d::CCLabelBMFont *>(
                menu->getChildByID(setting + "-val"))) {
          label->setString(std::to_string(val).c_str());
        }
      }
    }
  }

public:
  static StructureSettingsPopup *create() {
    auto ret = new StructureSettingsPopup();
    if (ret && ret->init()) {
      ret->autorelease();
      return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
  }
};

class $modify(MyEditorPauseLayer, EditorPauseLayer) {
  bool init(LevelEditorLayer *layer) {
    if (!EditorPauseLayer::init(layer))
      return false;

    auto menu = this->getChildByID("settings-menu");
    if (menu) {
      // Circular AS Settings Button in top-right
      auto logo = cocos2d::CCSprite::create("icon.png"_spr);
      if (logo) {
        logo->setScale(0.7f);
      }

      cocos2d::CCNode *settingsSpr = nullptr;
      if (logo) {
        settingsSpr = geode::CircleButtonSprite::create(
            logo, geode::CircleBaseColor::Green, geode::CircleBaseSize::Small);
      }

      if (!settingsSpr) {
        settingsSpr = cocos2d::CCSprite::createWithSpriteFrameName(
            "GJ_optionsBtn_001.png");
      }

      settingsSpr->setScale(0.8f); // Adjust global scale if needed

      auto settingsBtn = CCMenuItemSpriteExtra::create(
          settingsSpr, this, menu_selector(MyEditorPauseLayer::onSettings));
      settingsBtn->setID("structure-selector-settings"_spr);

      // Position top-right in the menu
      // The settings menu layout is usually handled by geode or the game,
      // but we can try to append it or use standard layout if available.
      // For now, let's just add it. The user said "top right of the editor
      // settings menu". We might need to adjust position manually if
      // updateLayout doesn't handle it how we want.
      menu->addChild(settingsBtn);
      menu->updateLayout();
    }

    return true;
  }

  void onSettings(CCObject *sender) {
    StructureSettingsPopup::create()->show();
  }
};

class $modify(MyEditorUI, EditorUI) {
  bool init(LevelEditorLayer *editorLayer) {
    if (!EditorUI::init(editorLayer))
      return false;
    return true;
  }

  void onToggleStructureSelect(CCObject *sender) {
    bool val = !Mod::get()->getSettingValue<bool>("auto-structure-select");
    Mod::get()->setSettingValue("auto-structure-select", val);

    auto btn = static_cast<CCMenuItemSpriteExtra *>(sender);
    btn->setColor(val ? cocos2d::ccColor3B{255, 255, 255}
                      : cocos2d::ccColor3B{100, 100, 100});
  }
  /**
   * Hook when a single object is selected.
   */
  void selectObject(GameObject *obj, bool filter) {
    EditorUI::selectObject(obj, filter);

    if (g_isSelectingStructure)
      return;
    if (!Mod::get()->getSettingValue<bool>("auto-structure-select"))
      return;
    if (!obj)
      return;

    g_isSelectingStructure = true;
    auto structure = findStructure(obj);
    if (structure.size() > 1) {
      auto arr = CCArray::create();
      for (auto o : structure) {
        arr->addObject(o);
      }
      this->selectObjects(arr, filter);
    }
    g_isSelectingStructure = false;
  }

  /**
   * Hook when multiple objects are selected (e.g., via swipe or multi-select).
   */
  void selectObjects(CCArray *objs, bool filter) {
    EditorUI::selectObjects(objs, filter);

    if (g_isSelectingStructure)
      return;
    if (!Mod::get()->getSettingValue<bool>("auto-structure-select"))
      return;
    if (!objs || objs->count() == 0)
      return;

    g_isSelectingStructure = true;
    std::set<GameObject *> fullStructure;
    for (int i = 0; i < objs->count(); ++i) {
      auto obj = static_cast<GameObject *>(objs->objectAtIndex(i));
      auto structure = findStructure(obj);
      fullStructure.insert(structure.begin(), structure.end());
    }

    // Only update selection if new objects were found.
    if (fullStructure.size() > static_cast<size_t>(objs->count())) {
      auto arr = CCArray::create();
      for (auto o : fullStructure) {
        arr->addObject(o);
      }
      this->selectObjects(arr, filter);
    }
    g_isSelectingStructure = false;
  }
};