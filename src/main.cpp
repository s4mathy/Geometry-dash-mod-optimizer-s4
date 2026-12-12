// Optimizer S4
//
// Solo toca el render: cuantas veces por segundo se dibuja la pantalla y que
// elementos visuales se dibujan. No hookea fisica, TPS, hitboxes, input,
// velocidad ni tiempos de intento. Algunas opciones visuales (fondo, suelo,
// decoracion...) pueden cambiar lo que ves, por eso estan apagadas por defecto.

#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/CCApplication.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/binding/CCMenuItemToggler.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/ui/Popup.hpp>

using namespace geode::prelude;

namespace {
	constexpr double kUnlimitedFPS = 1000.0;

	bool optEnabled() {
		return Mod::get()->getSettingValue<bool>("enabled");
	}

	double targetFPS() {
		if (Mod::get()->getSettingValue<bool>("unlimited")) return kUnlimitedFPS;
		return static_cast<double>(Mod::get()->getSettingValue<int64_t>("target-fps"));
	}

	// Opciones visuales. Se guardan en cache porque algunos hooks se llaman
	// miles de veces por segundo y leer los ajustes ahi seria lento.
	enum Opt {
		OptParticles, OptDeath, OptBackground, OptMiddleground,
		OptGround, OptTrails, OptDecoration, OptShake, OptGlow, OptHud, OptCount
	};
	constexpr char const* kOptKeys[OptCount] = {
		"hide-particles", "hide-death-effect", "hide-background", "hide-middleground",
		"hide-ground", "hide-trails", "hide-decoration", "no-shake", "hide-glow", "hide-hud"
	};
	bool g_enabled = true;
	bool g_opts[OptCount] = {};

	void reloadOpts() {
		g_enabled = optEnabled();
		for (int i = 0; i < OptCount; i++) {
			g_opts[i] = Mod::get()->getSettingValue<bool>(kOptKeys[i]);
		}
	}

	// Con el mod apagado no se aplica ninguna opcion.
	inline bool visualOn(Opt o) {
		return g_enabled && g_opts[o];
	}

	// Intervalo de animación que debe usarse en vez del que pide el juego.
	double effectiveInterval(double requested) {
		if (!optEnabled()) return requested;
		double fps = targetFPS();
		if (fps < 1.0) return requested;
		return 1.0 / fps;
	}

	// Fuerza al juego a re-aplicar el intervalo (pasa por el hook de abajo).
	void reapplyInterval() {
		auto app = CCApplication::sharedApplication();
		if (!app) return;
		// El valor que pasamos solo sirve de "original"; el hook lo sustituye
		// si el mod está activo, o lo deja tal cual (60 FPS) si no lo está.
		app->setAnimationInterval(1.0 / 60.0);
	}
}

// Único punto donde el mod interviene en el juego: el intervalo de dibujado.
class $modify(OptimizerApp, CCApplication) {
	void setAnimationInterval(double interval) {
		CCApplication::setAnimationInterval(effectiveInterval(interval));
	}
};

// ---------- Opciones visuales (no tocan la fisica) ----------

class $modify(OptimizerParticles, CCParticleSystemQuad) {
	void draw() {
		if (visualOn(OptParticles)) return;
		CCParticleSystemQuad::draw();
	}

	// Con las particulas ocultas tampoco se arma su geometria: ahorra CPU.
	// La vida de las particulas sigue igual, asi que se eliminan como siempre.
	void updateQuadWithParticle(tCCParticle* particle, CCPoint const& newPosition) {
		if (visualOn(OptParticles)) return;
		CCParticleSystemQuad::updateQuadWithParticle(particle, newPosition);
	}
};

class $modify(OptimizerPlayer, PlayerObject) {
	void playDeathEffect() {
		if (visualOn(OptDeath)) return;
		PlayerObject::playDeathEffect();
	}
};

// Fondo, suelo y estelas: se ocultan cada frame porque el juego los vuelve a mostrar.
// Al apagar una opcion vuelven al reiniciar el nivel.
class $modify(OptimizerPlay, PlayLayer) {
	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);
		if (!g_enabled) return;
		if (g_opts[OptBackground] && m_background) m_background->setVisible(false);
		if (g_opts[OptMiddleground] && m_middleground) m_middleground->setVisible(false);
		if (g_opts[OptGround]) {
			if (m_groundLayer) m_groundLayer->setVisible(false);
			if (m_groundLayer2) m_groundLayer2->setVisible(false);
		}
		if (g_opts[OptHud]) {
			if (m_progressBar) m_progressBar->setVisible(false);
			if (m_percentageLabel) m_percentageLabel->setVisible(false);
		}
		if (g_opts[OptTrails]) {
			for (auto player : { m_player1, m_player2 }) {
				if (!player) continue;
				if (player->m_regularTrail) player->m_regularTrail->setVisible(false);
				if (player->m_waveTrail) player->m_waveTrail->setVisible(false);
			}
		}
	}
};

// Decoracion = objetos sin hitbox; no se dibujan.
class $modify(OptimizerObject, GameObject) {
	void setVisible(bool visible) {
		if (visible && g_enabled && g_opts[OptDecoration] && m_isDecoration) visible = false;
		GameObject::setVisible(visible);
	}

	// Sin brillo no se crea el sprite extra de cada objeto con glow.
	void addGlow(gd::string frame) {
		if (visualOn(OptGlow)) return;
		GameObject::addGlow(frame);
	}
};

class $modify(OptimizerBaseLayer, GJBaseGameLayer) {
	void shakeCamera(float duration, float strength, float interval) {
		if (visualOn(OptShake)) return;
		GJBaseGameLayer::shakeCamera(duration, strength, interval);
	}
};

// ---------- Contador de FPS (solo informativo) ----------

class FpsCounter : public CCNode {
protected:
	CCLabelBMFont* m_label = nullptr;
	float m_accum = 0.f;
	int m_frames = 0;

	bool init() override {
		if (!CCNode::init()) return false;
		m_label = CCLabelBMFont::create("0 FPS", "bigFont.fnt");
		m_label->setScale(0.35f);
		m_label->setOpacity(190);
		this->addChild(m_label);
		this->setZOrder(100000);
		this->scheduleUpdate();
		this->reposition();
		return true;
	}

	void update(float dt) override {
		m_accum += dt;
		m_frames++;
		if (m_accum >= 0.5f) {
			m_label->setString(fmt::format("{} FPS", static_cast<int>(m_frames / m_accum + 0.5f)).c_str());
			m_accum = 0.f;
			m_frames = 0;
		}
	}

public:
	static FpsCounter* get() {
		static Ref<FpsCounter> inst = nullptr;
		if (!inst) {
			auto n = new FpsCounter();
			if (n->init()) {
				n->autorelease();
				inst = n;
			} else {
				CC_SAFE_DELETE(n);
			}
		}
		return inst;
	}

	void reposition() {
		auto win = CCDirector::get()->getWinSize();
		auto corner = Mod::get()->getSettingValue<std::string>("fps-corner");
		bool top = corner.find("Arriba") != std::string::npos;
		bool left = corner.find("izquierda") != std::string::npos;
		m_label->setAnchorPoint({ left ? 0.f : 1.f, top ? 1.f : 0.f });
		this->setPosition({ left ? 6.f : win.width - 6.f, top ? win.height - 6.f : 6.f });
	}
};

namespace {
	// Pone el contador como hijo de la escena indicada (lo saca de la anterior).
	void attachCounter(CCScene* scene) {
		if (!scene) return;
		auto counter = FpsCounter::get();
		if (!counter) return;
		if (counter->getParent() == scene) return;
		counter->removeFromParentAndCleanup(false);
		scene->addChild(counter, 100000);
	}

	void refreshCounter() {
		auto counter = FpsCounter::get();
		if (!counter) return;
		bool show = Mod::get()->getSettingValue<bool>("show-fps");
		if (show) {
			counter->reposition();
			attachCounter(CCDirector::get()->getRunningScene());
			counter->setVisible(true);
		} else {
			counter->setVisible(false);
		}
	}
}

// ---------- Botón en la pausa ----------

class OptimizerPopup : public Popup {
	static constexpr int kCount = 14;
	static constexpr char const* kKeys[kCount] = {
		"enabled", "unlimited", "show-fps",
		"hide-particles", "hide-death-effect", "hide-background",
		"hide-middleground", "hide-ground", "hide-trails", "hide-decoration", "no-shake",
		"hide-glow", "hide-hud"
	};
	static constexpr char const* kNames[kCount] = {
		"Activar Optimizer S4", "FPS sin limite", "Contador de FPS",
		"Quitar particulas", "Quitar efecto de muerte", "Quitar fondo",
		"Quitar fondo medio", "Quitar suelo", "Quitar estelas y ola", "Quitar decoracion", "Quitar sacudida",
		"Quitar brillo (glow)", "Quitar barra de progreso"
	};

	// isToggled() todavia tiene el valor anterior al toque
	void onToggle(CCObject* sender) {
		auto toggle = static_cast<CCMenuItemToggler*>(sender);
		Mod::get()->setSettingValue<bool>(kKeys[toggle->getTag()], !toggle->isToggled());
	}

	bool init() {
		if (!Popup::init(400.f, 230.f)) return false;
		this->setTitle("Optimizer S4");

		for (int i = 0; i < kCount; i++) {
			float x = i < 7 ? 28.f : 218.f;
			float y = 176.f - 24.f * (i % 7);
			auto toggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(OptimizerPopup::onToggle), .65f);
			toggle->setTag(i);
			toggle->toggle(Mod::get()->getSettingValue<bool>(kKeys[i]));
			toggle->setPosition({x, y});
			m_buttonMenu->addChild(toggle);

			auto label = CCLabelBMFont::create(kNames[i], "bigFont.fnt");
			label->setAnchorPoint({0.f, .5f});
			label->setPosition({x + 20.f, y});
			label->limitLabelWidth(140.f, .42f, .1f);
			m_mainLayer->addChild(label);
		}

		auto note = CCLabelBMFont::create("Algunas opciones pueden afectar la visibilidad", "chatFont.fnt");
		note->setScale(.55f);
		note->setOpacity(170);
		note->setPosition({200.f, 14.f});
		m_mainLayer->addChild(note);
		return true;
	}

public:
	static OptimizerPopup* create() {
		auto popup = new OptimizerPopup();
		if (popup->init()) {
			popup->autorelease();
			return popup;
		}
		delete popup;
		return nullptr;
	}
};

class $modify(OptimizerPauseLayer, PauseLayer) {
	void onOptimizerOptions(CCObject*) {
		OptimizerPopup::create()->show();
	}

	// Después de Node IDs, para que las columnas de botones ya tengan nombre
	static void onModify(auto& self) {
		(void) self.setHookPriorityAfterPost("PauseLayer::customSetup", "geode.node-ids");
	}

	void customSetup() {
		PauseLayer::customSetup();
		auto label = CCLabelBMFont::create("FPS", "bigFont.fnt");
		label->setScale(.55f);
		CCNode* sprite = CircleButtonSprite::create(label, CircleBaseColor::Green, CircleBaseSize::Small);
		if (!sprite) sprite = ButtonSprite::create("FPS", "goldFont.fnt", "GJ_button_01.png", .8f);

		// Dentro de la columna derecha, que acomoda los botones sin encimarlos
		auto column = this->getChildByID("right-button-menu");
		float size = 32.f;
		if (column) {
			// Mismo tamaño que los botones que ya están
			for (auto child : column->getChildrenExt()) {
				float width = child->getScaledContentSize().width;
				if (child->isVisible() && width >= 20.f && width <= 50.f) {
					size = width;
					break;
				}
			}
		}
		sprite->setScale(size / sprite->getContentSize().width);
		auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(OptimizerPauseLayer::onOptimizerOptions));
		button->setID("optimizer-options-button"_spr);

		if (column) {
			column->addChild(button);
			column->updateLayout();
			return;
		}
		// Sin Node IDs: esquina inferior izquierda
		auto menu = CCMenu::create();
		menu->setID("optimizer-options-menu"_spr);
		menu->setPosition({0.f, 0.f});
		button->setPosition({28.f, 28.f});
		menu->addChild(button);
		this->addChild(menu, 20);
	}
};

// Cada vez que cambia la escena, el contador (si está activo) se mueve a la nueva.
class $modify(OptimizerDirector, CCDirector) {
	void willSwitchToScene(CCScene* scene) {
		CCDirector::willSwitchToScene(scene);
		if (Mod::get()->getSettingValue<bool>("show-fps")) {
			attachCounter(scene);
		}
	}
};

$on_mod(Loaded) {
	reloadOpts();
	listenForSettingChanges<bool>("enabled", [](bool) { reloadOpts(); reapplyInterval(); });
	for (auto key : kOptKeys) {
		listenForSettingChanges<bool>(key, [](bool) { reloadOpts(); });
	}
	listenForSettingChanges<bool>("unlimited", [](bool) { reapplyInterval(); });
	listenForSettingChanges<int64_t>("target-fps", [](int64_t) { reapplyInterval(); });
	listenForSettingChanges<bool>("show-fps", [](bool) { refreshCounter(); });
	listenForSettingChanges<std::string>("fps-corner", [](std::string) { refreshCounter(); });

	// El juego aplica su intervalo al arrancar; lo re-aplicamos una vez cargado el mod
	// y mostramos el contador si estaba activado.
	Loader::get()->queueInMainThread([] {
		reapplyInterval();
		refreshCounter();
	});

	log::info("Optimizer S4 cargado: solo se modifica el render, la fisica no se toca.");
}
