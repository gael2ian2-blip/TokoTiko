#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/loader/Event.hpp>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#include <shellapi.h>
#endif

using namespace geode::prelude;

struct ShortItem {
    std::string id;
    std::string title;
    std::string author;
    std::string lang;
    std::string duration;
    std::string rating;
    bool flashes = false;
    int levelID = 0;
};

static std::string cleanForBMFont(std::string const& input) {
    std::string out;
    out.reserve(input.size());
    bool lastSpace = false;
    for (size_t i = 0; i < input.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        if (c >= 32 && c <= 126) {
            out.push_back(static_cast<char>(c));
            lastSpace = (c == ' ');
        } else {
            if (!lastSpace && !out.empty()) {
                out.push_back(' ');
                lastSpace = true;
            }
            if ((c & 0xE0) == 0xC0) i += 1;
            else if ((c & 0xF0) == 0xE0) i += 2;
            else if ((c & 0xF8) == 0xF0) i += 3;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

class TokoTikoLayer : public CCLayer {
protected:
    std::vector<ShortItem> m_shorts;
    int m_currentIndex = 0;

    CCLayerColor* m_cardBox = nullptr;
    CCNode* m_thumbContainer = nullptr;
    CCLabelBMFont* m_titleLbl = nullptr;
    CCLabelBMFont* m_authorLbl = nullptr;
    CCLabelBMFont* m_counterLbl = nullptr;
    CCLabelBMFont* m_statusLbl = nullptr;
    CCLabelBMFont* m_likeLbl = nullptr;
    CCMenuItemSpriteExtra* m_playLevelBtn = nullptr;

    async::TaskHolder<web::WebResponse> m_jsonListener;
    async::TaskHolder<web::WebResponse> m_thumbListener;

    bool init() override {
        if (!CCLayer::init()) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto bg = CCLayerColor::create({6, 6, 10, 255}, winSize.width, winSize.height);
        this->addChild(bg, -10);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        this->addChild(topMenu, 10);

        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        backSpr->setScale(0.75f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(TokoTikoLayer::onBack));
        backBtn->setPosition({24.f, winSize.height - 22.f});
        topMenu->addChild(backBtn);

        auto headerLbl = CCLabelBMFont::create("TokoTiko", "bigFont.fnt");
        headerLbl->setScale(0.55f);
        headerLbl->setColor({255, 70, 145});
        headerLbl->setPosition({winSize.width / 2.f, winSize.height - 20.f});
        this->addChild(headerLbl, 5);

        m_counterLbl = CCLabelBMFont::create("0 / 0", "goldFont.fnt");
        m_counterLbl->setScale(0.5f);
        m_counterLbl->setPosition({winSize.width - 42.f, winSize.height - 20.f});
        this->addChild(m_counterLbl, 5);

        float cardW = 165.f;
        float cardH = 248.f;
        float cardX = winSize.width / 2.f - cardW / 2.f - 18.f;
        float cardY = winSize.height / 2.f - cardH / 2.f - 6.f;

        auto border = CCLayerColor::create({235, 55, 130, 255}, cardW + 4.f, cardH + 4.f);
        border->setPosition({cardX - 2.f, cardY - 2.f});
        this->addChild(border, 1);

        m_cardBox = CCLayerColor::create({18, 18, 24, 255}, cardW, cardH);
        m_cardBox->setPosition({cardX, cardY});
        this->addChild(m_cardBox, 2);

        m_thumbContainer = CCNode::create();
        m_thumbContainer->setPosition({cardW / 2.f, cardH / 2.f + 16.f});
        m_cardBox->addChild(m_thumbContainer, 1);

        auto infoShade = CCLayerColor::create({0, 0, 0, 210}, cardW, 66.f);
        infoShade->setPosition({0.f, 0.f});
        m_cardBox->addChild(infoShade, 3);

        m_authorLbl = CCLabelBMFont::create("@ComunidadGD", "goldFont.fnt");
        m_authorLbl->setScale(0.42f);
        m_authorLbl->setAnchorPoint({0.f, 0.5f});
        m_authorLbl->setPosition({8.f, 52.f});
        m_cardBox->addChild(m_authorLbl, 4);

        m_titleLbl = CCLabelBMFont::create("Cargando clips...", "bigFont.fnt");
        m_titleLbl->setScale(0.32f);
        m_titleLbl->setAnchorPoint({0.f, 0.5f});
        m_titleLbl->setPosition({8.f, 34.f});
        m_cardBox->addChild(m_titleLbl, 4);

        auto cardMenu = CCMenu::create();
        cardMenu->setPosition({0.f, 0.f});
        m_cardBox->addChild(cardMenu, 6);

        auto watchSpr = ButtonSprite::create("Ver Clip", "bigFont.fnt", "GJ_button_01.png", 0.6f);
        watchSpr->setScale(0.55f);
        auto watchBtn = CCMenuItemSpriteExtra::create(watchSpr, this, menu_selector(TokoTikoLayer::onWatchShort));
        watchBtn->setPosition({cardW / 2.f, 14.f});
        cardMenu->addChild(watchBtn);

        float sideX = cardX + cardW + 46.f;

        auto likeSpr = CCSprite::createWithSpriteFrameName("gj_heartOn_001.png");
        likeSpr->setScale(0.95f);
        auto likeBtn = CCMenuItemSpriteExtra::create(likeSpr, this, menu_selector(TokoTikoLayer::onToggleLike));
        likeBtn->setPosition({sideX, cardY + cardH - 35.f});
        topMenu->addChild(likeBtn);

        m_likeLbl = CCLabelBMFont::create("Me gusta", "chatFont.fnt");
        m_likeLbl->setScale(0.52f);
        m_likeLbl->setPosition({sideX, cardY + cardH - 56.f});
        this->addChild(m_likeLbl, 5);

        auto playLvlSpr = ButtonSprite::create("Jugar ID", "goldFont.fnt", "GJ_button_01.png", 0.55f);
        playLvlSpr->setScale(0.52f);
        m_playLevelBtn = CCMenuItemSpriteExtra::create(playLvlSpr, this, menu_selector(TokoTikoLayer::onPlayLevel));
        m_playLevelBtn->setPosition({sideX, cardY + cardH - 92.f});
        m_playLevelBtn->setVisible(false);
        topMenu->addChild(m_playLevelBtn);

        auto prevSpr = ButtonSprite::create("Anterior", "bigFont.fnt", "GJ_button_04.png", 0.55f);
        prevSpr->setScale(0.52f);
        auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(TokoTikoLayer::onPrev));
        prevBtn->setPosition({sideX, cardY + 62.f});
        topMenu->addChild(prevBtn);

        auto nextSpr = ButtonSprite::create("Siguiente", "bigFont.fnt", "GJ_button_05.png", 0.55f);
        nextSpr->setScale(0.52f);
        auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(TokoTikoLayer::onNext));
        nextBtn->setPosition({sideX, cardY + 26.f});
        topMenu->addChild(nextBtn);

        m_statusLbl = CCLabelBMFont::create("Descargando shorts.json...", "chatFont.fnt");
        m_statusLbl->setScale(0.65f);
        m_statusLbl->setPosition({winSize.width / 2.f, 14.f});
        this->addChild(m_statusLbl, 5);

        this->setKeypadEnabled(true);
        this->setMouseEnabled(true);
        this->fetchShorts();
        return true;
    }
    void fetchShorts() {
        auto req = web::WebRequest();
        m_jsonListener.spawn(
            req.get("https://githubusercontent.com"),
            [this](web::WebResponse res) {
                if (!res.ok()) {
                    if (m_statusLbl) m_statusLbl->setString("Error al cargar shorts.json");
                    return;
                }
                auto parsed = res.json();
                if (!parsed) {
                    if (m_statusLbl) m_statusLbl->setString("Error de formato en shorts.json");
                    return;
                }
                auto root = parsed.unwrap();
                m_shorts.clear();
                if (root.contains("shorts") && root["shorts"].isArray()) {
                    for (auto const& item : root["shorts"]) {
                        ShortItem s;
                        s.id = item["id"].asString().unwrapOr("");
                        s.title = item["title"].asString().unwrapOr("Clip GD");
                        s.author = item["author"].asString().unwrapOr("Comunidad GD");
                        s.lang = item["lang"].asString().unwrapOr("es");
                        s.duration = item["duration"].asString().unwrapOr("0:30");
                        s.rating = item["rating"].asString().unwrapOr("0+");
                        s.flashes = item["flashes"].asBool().unwrapOr(false);
                        s.levelID = static_cast<int>(item["levelID"].asInt().unwrapOr(0));
                        if (!s.id.empty()) m_shorts.push_back(s);
                    }
                }
                if (m_statusLbl) m_statusLbl->setString("TokoTiko v1.0.0 | Ecosistema GeoPhone");
                m_currentIndex = 0;
                this->showCurrentShort();
            }
        );
    }

    void showCurrentShort() {
        if (m_shorts.empty()) return;
        if (m_currentIndex < 0) m_currentIndex = static_cast<int>(m_shorts.size()) - 1;
        if (m_currentIndex >= static_cast<int>(m_shorts.size())) m_currentIndex = 0;

        auto const& s = m_shorts[m_currentIndex];

        if (m_counterLbl) {
            m_counterLbl->setString(fmt::format("{} / {}", m_currentIndex + 1, m_shorts.size()).c_str());
        }
        if (m_authorLbl) {
            m_authorLbl->setString(fmt::format("@{} | {} | {}", cleanForBMFont(s.author), s.duration, s.rating).c_str());
        }
        if (m_titleLbl) {
            std::string t = cleanForBMFont(s.title);
            if (t.size() > 28) t = t.substr(0, 25) + "...";
            m_titleLbl->setString(t.c_str());
        }
        if (m_playLevelBtn) {
            m_playLevelBtn->setVisible(s.levelID > 0);
        }

        bool liked = Mod::get()->getSavedValue<bool>(fmt::format("like_{}", s.id), false);
        if (m_likeLbl) {
            m_likeLbl->setString(liked ? "Te gusta" : "Me gusta");
            m_likeLbl->setColor(liked ? ccColor3B{255, 95, 155} : ccColor3B{220, 220, 220});
        }

        m_thumbContainer->removeAllChildren();
        std::string url = fmt::format("https://ytimg.com{}/hqdefault.jpg", s.id);
        auto req = web::WebRequest();
        m_thumbListener.spawn(req.get(url), [this](web::WebResponse res) {
            if (!res.ok() || !m_thumbContainer) return;
            auto bytes = res.data();
            if (bytes.empty()) return;
            auto img = new CCImage();
            if (img->initWithImageData(const_cast<uint8_t*>(bytes.data()), bytes.size())) {
                auto tex = new CCTexture2D();
                if (tex->initWithImage(img)) {
                    auto spr = CCSprite::createWithTexture(tex);
                    if (spr) {
                        spr->setScaleX(161.f / spr->getContentSize().width);
                        spr->setScaleY(175.f / spr->getContentSize().height);
                        m_thumbContainer->addChild(spr);
                    }
                    tex->release();
                }
            }
            img->release();
        });
    }

    void onPrev(CCObject*) { m_currentIndex--; this->showCurrentShort(); }
    void onNext(CCObject*) { m_currentIndex++; this->showCurrentShort(); }
#ifdef GEODE_IS_WINDOWS
    bool scrollWheel(float y, float x) override {
        if (y < 0) this->onNext(nullptr);
        else if (y > 0) this->onPrev(nullptr);
        return true;
    }
#endif

    void onToggleLike(CCObject*) {
        if (m_shorts.empty()) return;
        std::string key = fmt::format("like_{}", m_shorts[m_currentIndex].id);
        bool cur = Mod::get()->getSavedValue<bool>(key, false);
        Mod::get()->setSavedValue(key, !cur);
        this->showCurrentShort();
    }

    void onPlayLevel(CCObject*) {
        if (m_shorts.empty()) return;
        int lvlID = m_shorts[m_currentIndex].levelID;
        if (lvlID <= 0) return;
        auto searchObj = GJSearchObject::create(SearchType::Search, fmt::format("{}", lvlID));
        CCDirector::sharedDirector()->pushScene(
            CCTransitionFade::create(0.3f, LevelBrowserLayer::scene(searchObj))
        );
    }

    void onWatchShort(CCObject*) {
        if (m_shorts.empty()) return;
        std::string url = fmt::format("https://youtube.com{}", m_shorts[m_currentIndex].id);
#ifdef GEODE_IS_WINDOWS
        std::string cmd = fmt::format("--app=\"{}\" --window-size=480,820", url);
        HINSTANCE res = ShellExecuteA(nullptr, "open", "msedge.exe", cmd.c_str(), nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<intptr_t>(res) <= 32) {
            web::openLinkInBrowser(url);
        }
#else
        web::openLinkInBrowser(url);
#endif
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->popSceneWithTransition(0.3f, PopTransition::kPopTransitionFade);
    }

    void keyBackClicked() override {
        this->onBack(nullptr);
    }

public:
    static TokoTikoLayer* create() {
        auto ret = new TokoTikoLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    static CCScene* scene() {
        auto scene = CCScene::create();
        scene->addChild(TokoTikoLayer::create());
        return scene;
    }
};

class $modify(TokoTikoMenuLayer, MenuLayer) {
    bool init() override {
        if (!MenuLayer::init()) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto iconSpr = CCSprite::create("logo.png"_spr);
        if (!iconSpr) {
            iconSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
            iconSpr->setScale(0.65f);
        } else {
            iconSpr->setScale(34.f / iconSpr->getContentSize().width);
        }

        auto btn = CCMenuItemSpriteExtra::create(
            iconSpr,
            this,
            menu_selector(TokoTikoMenuLayer::onOpenTokoTiko)
        );
        btn->setID("tokotiko-button"_spr);

        auto customMenu = CCMenu::create();
        customMenu->setID("tokotiko-menu"_spr);
        customMenu->setPosition({winSize.width - 42.f, 108.f});
        customMenu->addChild(btn);
        this->addChild(customMenu, 100);

        return true;
    }

    void onOpenTokoTiko(CCObject*) {
        CCDirector::sharedDirector()->pushScene(
            CCTransitionFade::create(0.3f, TokoTikoLayer::scene())
        );
    }
};
