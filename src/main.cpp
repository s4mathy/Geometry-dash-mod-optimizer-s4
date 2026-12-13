// Optimizer S4
//
// Solo toca el render: cuantas veces por segundo se dibuja la pantalla y que
// elementos visuales se dibujan. No hookea fisica, TPS, hitboxes, input,
// velocidad ni tiempos de intento. Algunas opciones visuales (fondo, suelo,
// decoracion...) pueden cambiar lo que ves, por eso estan apagadas por defecto.

#include <Geode/Geode.hpp>
#include <chrono>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/CCApplication.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCParticleSystem.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/CCSpriteBatchNode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/ShaderLayer.hpp>
#if __has_include(<Geode/ui/GeodeUI.hpp>)
#include <Geode/ui/GeodeUI.hpp>
#endif
#if __has_include(<Geode/ui/General.hpp>)
#include <Geode/ui/General.hpp>
#endif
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

	// ---- Perfilador: mide logica (scheduler) y dibujado por frame ----
	using Clock = std::chrono::steady_clock;
	bool g_profile = false;
	double g_frameUpd = 0.0;                      // ms de logica del frame actual
	int g_frameBatches = 0, g_frameQuads = 0;     // lotes y quads dibujados en el frame actual
	double g_sumUpd = 0.0, g_sumDraw = 0.0;
	long g_sumBatches = 0, g_sumQuads = 0;
	int g_sumFrames = 0;

	inline double msSince(Clock::time_point t) {
		return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
	}

	struct ProfileAvg { double upd, draw; long batches, quads; };

	// Promedio por frame desde la ultima vez, y reinicia los acumuladores.
	ProfileAvg takeProfile() {
		ProfileAvg a{0, 0, 0, 0};
		if (g_sumFrames > 0) {
			a.upd = g_sumUpd / g_sumFrames;
			a.draw = g_sumDraw / g_sumFrames;
			a.batches = g_sumBatches / g_sumFrames;
			a.quads = g_sumQuads / g_sumFrames;
		}
		g_sumUpd = g_sumDraw = 0.0;
		g_sumBatches = g_sumQuads = 0;
		g_sumFrames = 0;
		return a;
	}

	// Opciones visuales. Se guardan en cache porque algunos hooks se llaman
	// miles de veces por segundo y leer los ajustes ahi seria lento.
	enum Opt {
		OptParticles, OptDeath, OptBackground, OptMiddleground,
		OptGround, OptTrails, OptDecoration, OptShake, OptGlow, OptHud,
		OptParticleHalf, OptCullSkip, OptMenuCap,
		OptShaders, OptPauseCap, OptFreeTextures, OptOffscreenParticles, OptCount
	};
	constexpr char const* kOptKeys[OptCount] = {
		"hide-particles", "hide-death-effect", "hide-background", "hide-middleground",
		"hide-ground", "hide-trails", "hide-decoration", "no-shake", "hide-glow", "hide-hud",
		"half-particle-rate", "cull-skip", "menu-cap",
		"hide-shaders", "pause-cap", "free-textures", "offscreen-particles"
	};
	bool g_enabled = true;
	bool g_opts[OptCount] = {};
	bool g_inGameplay = false;   // true dentro de un nivel o del editor
	bool g_paused = false;       // true con el menu de pausa abierto
	int g_visInterval = 2;       // cada cuantos frames se actualiza el culling
	unsigned g_visFrame = 0;
	int g_menuFps = 60;          // tope de FPS en menus (si la opcion esta activa)
	int g_pauseFps = 60;         // tope de FPS en pausa (si la opcion esta activa)

	void reloadOpts() {
		g_enabled = optEnabled();
		g_profile = g_enabled && Mod::get()->getSettingValue<bool>("show-profiler");
		g_menuFps = static_cast<int>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("menu-fps"), 10, 240));
		g_pauseFps = static_cast<int>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("pause-fps"), 10, 240));
		g_visInterval = static_cast<int>(std::max<int64_t>(2, Mod::get()->getSettingValue<int64_t>("visibility-interval")));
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
		// EXP: fuera de niveles y editor, tope configurable (nunca sube del FPS objetivo)
		if (g_opts[OptMenuCap] && !g_inGameplay) fps = std::min(fps, static_cast<double>(g_menuFps));
		// EXP: en pausa, tope configurable
		if (g_opts[OptPauseCap] && g_paused) fps = std::min(fps, static_cast<double>(g_pauseFps));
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
		if (visualOn(OptOffscreenParticles)) {
			// EXP: emisor fuera de pantalla (con margen) = no se dibuja
			if (auto parent = this->getParent()) {
				auto world = parent->convertToWorldSpace(this->getPosition());
				auto win = CCDirector::get()->getWinSize();
				if (world.x < -150.f || world.x > win.width + 150.f || world.y < -150.f || world.y > win.height + 150.f) return;
			}
		}
		CCParticleSystemQuad::draw();
	}

	// Con las particulas ocultas tampoco se arma su geometria: ahorra CPU.
	// La vida de las particulas sigue igual, asi que se eliminan como siempre.
	void updateQuadWithParticle(tCCParticle* particle, CCPoint const& newPosition) {
		if (visualOn(OptParticles)) return;
		CCParticleSystemQuad::updateQuadWithParticle(particle, newPosition);
	}
};

// Sin shaders: se dibuja el nivel normal, sin el paso de shader ni sus calculos.
class $modify(OptimizerShader, ShaderLayer) {
	void visit() {
		if (visualOn(OptShaders)) {
			CCNode::visit();
			return;
		}
		ShaderLayer::visit();
	}

	void performCalculations() {
		if (visualOn(OptShaders)) return;
		ShaderLayer::performCalculations();
	}
};

// EXP: cada sistema de particulas se actualiza un frame si y otro no, con el doble de dt.
class $modify(OptimizerParticleRate, CCParticleSystem) {
	struct Fields {
		bool odd = false;
		float acc = 0.f;
	};

	void update(float dt) {
		if (!visualOn(OptParticleHalf)) {
			CCParticleSystem::update(dt);
			return;
		}
		auto f = m_fields.self();
		f->acc += dt;
		f->odd = !f->odd;
		if (f->odd) return;
		float total = f->acc;
		f->acc = 0.f;
		CCParticleSystem::update(total);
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
	// EXP: la visibilidad de objetos (culling) se actualiza solo cada N frames.
	void updateVisibility(float dt) {
		if (visualOn(OptCullSkip) && (g_visFrame++ % static_cast<unsigned>(g_visInterval)) != 0) return;
		PlayLayer::updateVisibility(dt);
	}

	// EXP: marca la pausa para poder limitar los FPS mientras dura.
	void pauseGame(bool unfocused) {
		PlayLayer::pauseGame(unfocused);
		if (!g_paused) {
			g_paused = true;
			if (g_opts[OptPauseCap]) reapplyInterval();
		}
	}

	void resume() {
		PlayLayer::resume();
		if (g_paused) {
			g_paused = false;
			if (g_opts[OptPauseCap]) reapplyInterval();
		}
	}

	// EXP: libera texturas sin usar al terminar de cargar el nivel.
	void setupHasCompleted() {
		PlayLayer::setupHasCompleted();
		if (visualOn(OptFreeTextures)) CCTextureCache::sharedTextureCache()->removeUnusedTextures();
	}

	// Al reiniciar el intento el culling vuelve a correr de inmediato.
	void resetLevel() {
		g_visFrame = 0;
		PlayLayer::resetLevel();
	}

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
#if GEODE_COMP_GD_VERSION >= 22091
	void addGlow(std::string frame) {
#else
	void addGlow(gd::string frame) {
#endif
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

// ---------- Perfilador (solo mide, no cambia nada) ----------

class $modify(OptimizerProfScheduler, CCScheduler) {
	void update(float dt) {
		if (!g_profile) {
			CCScheduler::update(dt);
			return;
		}
		auto t0 = Clock::now();
		CCScheduler::update(dt);
		g_frameUpd += msSince(t0);
	}
};

class $modify(OptimizerProfBatch, CCSpriteBatchNode) {
	void draw() {
		if (g_profile) {
			g_frameBatches++;
			if (auto atlas = this->getTextureAtlas()) g_frameQuads += static_cast<int>(atlas->getTotalQuads());
		}
		CCSpriteBatchNode::draw();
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
			auto text = fmt::format("{} FPS", static_cast<int>(m_frames / m_accum + 0.5f));
			if (g_profile) {
				auto a = takeProfile();
				text += fmt::format("\nlogica {:.1f} ms | dibujo {:.1f} ms\n{} lotes | {} quads", a.upd, a.draw, a.batches, a.quads);
			}
			m_label->setString(text.c_str());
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
		bool show = Mod::get()->getSettingValue<bool>("show-fps") || Mod::get()->getSettingValue<bool>("show-profiler");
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

// ---------- Ventana de experimentales (con aviso previo y descripcion de cada una) ----------

class OptimizerExpPopup : public Popup {
	static constexpr char const* kKeys[] = {
		"half-particle-rate", "cull-skip", "menu-cap", "pause-cap", "free-textures", "offscreen-particles"
	};
	static constexpr char const* kNames[] = {
		"Particulas a mitad de frecuencia", "Culling cada N frames", "FPS en menus",
		"FPS en pausa", "Liberar texturas al entrar", "Sin particulas fuera de pantalla"
	};
	static constexpr char const* kDescs[] = {
		"Actualiza cada sistema de particulas un frame si y otro no, con el doble de tiempo.\n\nMenos CPU cuando hay muchas particulas. Puede verse un poco menos fluido.",
		"Actualiza la visibilidad de los objetos (culling) solo cada N frames. N se cambia en los ajustes del mod (de 2 a 6).\n\nMenos CPU en niveles grandes. Con FPS altos casi no se nota, pero puede aparecer algun objeto un instante tarde.",
		"Fuera de los niveles y del editor usa como maximo los FPS que elijas con los botones - y +.\n\nMenos calor y menos bateria en los menus. No cambia los FPS dentro del nivel.",
		"Mientras el juego esta en pausa usa como maximo los FPS que elijas con los botones - y +.\n\nAhorra calor y bateria cuando dejas el nivel en pausa.",
		"Al cargar un nivel libera de la memoria las texturas que ya no se usan.\n\nPuede reducir tirones en celulares con poca RAM. La carga del nivel puede tardar un poco mas.",
		"No dibuja las particulas cuyo emisor esta fuera de la pantalla.\n\nMenos trabajo de dibujo. Puede cortar particulas que aun se ven cerca del borde."
	};
	static constexpr int kCount = static_cast<int>(std::size(kKeys));
	static_assert(std::size(kKeys) == std::size(kNames), "kKeys y kNames deben tener la misma cantidad");
	static_assert(std::size(kKeys) == std::size(kDescs), "kKeys y kDescs deben tener la misma cantidad");

	// Opciones que llevan un valor de FPS que se cambia con - y +
	static constexpr char const* fpsKey(int i) {
		return i == 2 ? "menu-fps" : i == 3 ? "pause-fps" : nullptr;
	}
	CCLabelBMFont* m_fpsLabel[kCount] = {};

	void onToggle(CCObject* sender) {
		auto toggle = static_cast<CCMenuItemToggler*>(sender);
		Mod::get()->setSettingValue<bool>(kKeys[toggle->getTag()], !toggle->isToggled());
	}

	// tag = fila * 2 + (1 si es +)
	void onFps(CCObject* sender) {
		int tag = static_cast<CCNode*>(sender)->getTag();
		int i = tag / 2;
		auto key = fpsKey(i);
		if (!key) return;
		int64_t value = Mod::get()->getSettingValue<int64_t>(key);
		value = std::clamp<int64_t>(value + ((tag % 2) ? 10 : -10), 10, 240);
		Mod::get()->setSettingValue<int64_t>(key, value);
		if (m_fpsLabel[i]) m_fpsLabel[i]->setString(fmt::format("{}", value).c_str());
	}

	void onInfo(CCObject* sender) {
		int i = static_cast<CCNode*>(sender)->getTag();
		FLAlertLayer::create(kNames[i], kDescs[i], "OK")->show();
	}

	bool init() {
		if (!Popup::init(400.f, 250.f)) return false;
		this->setTitle("Experimentales");

		for (int i = 0; i < kCount; i++) {
			float y = 192.f - 28.f * i;
			auto toggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(OptimizerExpPopup::onToggle), .65f);
			toggle->setTag(i);
			toggle->toggle(Mod::get()->getSettingValue<bool>(kKeys[i]));
			toggle->setPosition({28.f, y});
			m_buttonMenu->addChild(toggle);

			auto label = CCLabelBMFont::create(kNames[i], "bigFont.fnt");
			label->setAnchorPoint({0.f, .5f});
			label->setPosition({48.f, y});
			label->limitLabelWidth(fpsKey(i) ? 185.f : 280.f, .5f, .1f);
			m_mainLayer->addChild(label);

			if (auto key = fpsKey(i)) {
				auto minusSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
				minusSprite->setScale(.45f);
				auto minus = CCMenuItemSpriteExtra::create(minusSprite, this, menu_selector(OptimizerExpPopup::onFps));
				minus->setTag(i * 2);
				minus->setPosition({262.f, y});
				m_buttonMenu->addChild(minus);

				m_fpsLabel[i] = CCLabelBMFont::create(fmt::format("{}", Mod::get()->getSettingValue<int64_t>(key)).c_str(), "bigFont.fnt");
				m_fpsLabel[i]->setScale(.45f);
				m_fpsLabel[i]->setPosition({298.f, y});
				m_mainLayer->addChild(m_fpsLabel[i]);

				auto plusSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
				plusSprite->setScale(.45f);
				plusSprite->setFlipX(true);
				auto plus = CCMenuItemSpriteExtra::create(plusSprite, this, menu_selector(OptimizerExpPopup::onFps));
				plus->setTag(i * 2 + 1);
				plus->setPosition({334.f, y});
				m_buttonMenu->addChild(plus);
			}

			auto icon = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
			icon->setScale(.6f);
			auto info = CCMenuItemSpriteExtra::create(icon, this, menu_selector(OptimizerExpPopup::onInfo));
			info->setTag(i);
			info->setPosition({372.f, y});
			m_buttonMenu->addChild(info);
		}

		auto note = CCLabelBMFont::create("Pueden fallar. Si algo se ve mal, apagalas. Toca (i) para ver que hace cada una.", "chatFont.fnt");
		note->setScale(.5f);
		note->setOpacity(170);
		note->setPosition({200.f, 14.f});
		m_mainLayer->addChild(note);
		return true;
	}

public:
	static OptimizerExpPopup* create() {
		auto popup = new OptimizerExpPopup();
		if (popup->init()) {
			popup->autorelease();
			return popup;
		}
		delete popup;
		return nullptr;
	}
};

// ---------- Ventana principal ----------

class OptimizerPopup : public Popup {
	static constexpr char const* kKeys[] = {
		"enabled", "unlimited", "show-fps", "show-profiler",
		"hide-particles", "hide-death-effect", "hide-background",
		"hide-middleground", "hide-ground", "hide-trails", "hide-decoration", "no-shake",
		"hide-glow", "hide-hud", "hide-shaders"
	};
	static constexpr char const* kNames[] = {
		"Activar Optimizer S4", "FPS sin limite", "Contador de FPS", "Perfil de rendimiento",
		"Quitar particulas", "Quitar efecto de muerte", "Quitar fondo",
		"Quitar fondo medio", "Quitar suelo", "Quitar estelas y ola", "Quitar decoracion", "Quitar sacudida",
		"Quitar brillo (glow)", "Quitar barra de progreso", "Quitar shaders"
	};

	// El tamano sale de la lista, nunca a mano (antes un conteo mal puesto dejaba un texto nulo y crasheaba).
	static constexpr int kCount = static_cast<int>(std::size(kKeys));
	static_assert(std::size(kKeys) == std::size(kNames), "kKeys y kNames deben tener la misma cantidad");
	static constexpr int kPerColumn = (kCount + 1) / 2;

	// isToggled() todavia tiene el valor anterior al toque
	void onToggle(CCObject* sender) {
		auto toggle = static_cast<CCMenuItemToggler*>(sender);
		Mod::get()->setSettingValue<bool>(kKeys[toggle->getTag()], !toggle->isToggled());
	}

	// Aviso antes de entrar a las opciones experimentales
	void onExperimental(CCObject*) {
		createQuickPopup(
			"Experimentales",
			"Estas opciones son <cr>experimentales</c> y algunas pueden <cr>fallar</c> o cerrar el juego.\n\nSi algo falla, apagalas desde aqui.\n\nContinuar?",
			"Cancelar", "OK",
			[](FLAlertLayer*, bool btn2) {
				if (btn2) OptimizerExpPopup::create()->show();
			}
		);
	}

	bool init() {
		if (!Popup::init(400.f, 275.f)) return false;
		this->setTitle("Optimizer S4");

		for (int i = 0; i < kCount; i++) {
			float x = i < kPerColumn ? 28.f : 218.f;
			float y = 222.f - 22.f * (i % kPerColumn);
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

		auto exp = CCMenuItemSpriteExtra::create(
			ButtonSprite::create("Experimentales", "goldFont.fnt", "GJ_button_05.png", .7f),
			this, menu_selector(OptimizerPopup::onExperimental)
		);
		exp->setPosition({200.f, 42.f});
		m_buttonMenu->addChild(exp);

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
		{
			bool gameplay = false;
			if (scene && scene->getChildren()) {
				for (auto child : CCArrayExt<CCNode*>(scene->getChildren())) {
					if (typeinfo_cast<PlayLayer*>(child) || typeinfo_cast<LevelEditorLayer*>(child)) {
						gameplay = true;
						break;
					}
				}
			}
			bool wasPaused = g_paused;
			g_paused = false;
			if (gameplay != g_inGameplay || wasPaused) {
				g_inGameplay = gameplay;
				if (g_opts[OptMenuCap] || g_opts[OptPauseCap]) reapplyInterval();
			}
		}
		if (Mod::get()->getSettingValue<bool>("show-fps") || Mod::get()->getSettingValue<bool>("show-profiler")) {
			attachCounter(scene);
		}
	}

	// Mide el frame completo; dibujo = total - logica (el scheduler corre dentro de drawScene).
	void drawScene() {
		if (!g_profile) {
			CCDirector::drawScene();
			return;
		}
		auto t0 = Clock::now();
		g_frameUpd = 0.0;
		g_frameBatches = 0;
		g_frameQuads = 0;
		CCDirector::drawScene();
		double total = msSince(t0);
		g_sumUpd += g_frameUpd;
		g_sumDraw += std::max(0.0, total - g_frameUpd);
		g_sumBatches += g_frameBatches;
		g_sumQuads += g_frameQuads;
		g_sumFrames++;
	}
};

$on_mod(Loaded) {
	reloadOpts();
	listenForSettingChanges<bool>("enabled", [](bool) { reloadOpts(); reapplyInterval(); });
	for (auto key : kOptKeys) {
		listenForSettingChanges<bool>(key, [](bool) { reloadOpts(); });
	}
	listenForSettingChanges<bool>("menu-cap", [](bool) { reloadOpts(); reapplyInterval(); });
	listenForSettingChanges<bool>("pause-cap", [](bool) { reloadOpts(); reapplyInterval(); });
	listenForSettingChanges<int64_t>("menu-fps", [](int64_t) { reloadOpts(); reapplyInterval(); });
	listenForSettingChanges<int64_t>("pause-fps", [](int64_t) { reloadOpts(); reapplyInterval(); });
	listenForSettingChanges<int64_t>("visibility-interval", [](int64_t) { reloadOpts(); });
	listenForSettingChanges<bool>("unlimited", [](bool) { reapplyInterval(); });
	listenForSettingChanges<int64_t>("target-fps", [](int64_t) { reapplyInterval(); });
	listenForSettingChanges<bool>("show-fps", [](bool) { refreshCounter(); });
	listenForSettingChanges<bool>("show-profiler", [](bool) { reloadOpts(); refreshCounter(); });
	listenForSettingChanges<std::string>("fps-corner", [](std::string) { refreshCounter(); });

	// El juego aplica su intervalo al arrancar; lo re-aplicamos una vez cargado el mod
	// y mostramos el contador si estaba activado.
	Loader::get()->queueInMainThread([] {
		reapplyInterval();
		refreshCounter();
	});

	log::info("Optimizer S4 cargado: solo se modifica el render, la fisica no se toca.");
}
