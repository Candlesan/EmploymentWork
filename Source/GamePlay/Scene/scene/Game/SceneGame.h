#pragma once
// ゲームオブジェクト
#include "Gameplay/Scene/Manager/Scene.h"
#include "GamePlay/Scene/scene/Pause/PauseMenu.h"
#include "GamePlay/Scene/scene/Retry/RetryMenu.h"

#include "Gameplay/Object/Camera/DebugCamera/DebugCamera.h"
#include "Gameplay/Object/Camera/GameCamera/GameCamera.h"
#include "GamePlay/Object/Particle/Compute_Particle.h"

// モデル
#include "Gameplay/Object/Stage/Stage.h"
#include "GamePlay/Object/Character/Enemy/Enemy.h"

// 当たり判定
#include "GamePlay/Object/Collision/CollisionManager.h"

// UI
#include "GamePlay/Object/Character/Player/PlayerUI.h"
#include "GamePlay/Object/Character/Enemy/EnemyUI.h"

// シェーダー
#include "System/Shader/SceneRenderEnv/SceneRenderEnv.h"

// エディター
#include "System/UI/EffectEditor/EffectEditor.h"
#include "System/UI/UIEditor/UIEditor.h"
#include "System/UI/UIEditor/UICanvas.h"

#include <memory>
#include <string>


// ゲームシーン
class SceneGame : public Scene
{
private:
	struct CameraShot
	{
		Character* target;   // 誰を映すか
		float duration;      // 何秒
		float range;         // 距離
		float pitch;         // 見上げる・見下ろす角度（真上なら 80 度くらい）
		float yawSpeed;      // 回り込む速さ
	};

public:
	SceneGame() {};
	~SceneGame() override {};

	// 初期化
	void Initialize() override;

	// 終了化
	void Finalize() override;

	// 更新処理
	void Update(float elapsedTime) override;

	// 描画処理
	void Render() override;

	void RenderCharacterShadowMap();

	// GUI描画
	void DrawGUI() override;

	// 画面比率修正関数
	void OnResize(float width, float height);

private:
	// キャラクターのPBRの調整
	void DrawModelMaterialEditor(const char* label, Character* character);

	// 保存・読み込み
	void Save(const std::string& path, Character* character);
	void Load(const std::string& path, Character* character);

	// デバック表示のON/OFFを切り替える関数
	void ShowDebugSwitch();

	// ショットを順番に再生する関数
	void UpdateFinishCamera(float elapsedTime);
private:
	// 3Dモデル
	std::unique_ptr<Stage> stage;
	std::unique_ptr<Enemy> enemy;

	// カメラ
	std::unique_ptr<GameCamera> gameCamera;
	std::unique_ptr<DebugCamera> debugCamera;

	SceneRenderEnv sceneRender;

	// カメラのモード定義
	enum class CameraMode
	{
		Game,   // 三人称視点
		Debug   // フリーカメラ
	};
	CameraMode cameraMode = CameraMode::Game; // 初期状態はゲーム用
	float cameraRange = 10.0f; // プレイヤーとの距離
	DirectX::XMFLOAT3 cameraAngle = { 0, 0, 0 }; // 回転値

	PointLight playerLight; // 周りを照らす用の弱い照明
	PointLight enemyLight;
	PointLight playerFaceLight; // キャラクターの顔を照らすライト
	PointLight enemyFaceLight;
	DirectX::XMFLOAT3 playerLightPos = { 1, 2.63f, 1.17f };
	DirectX::XMFLOAT3 enemyLightPos  = { 1, 2.63f, 1.17f };

	// キャラクターの影
	float characterShadowAttenuation = 0.0f;
	float characterShadowBias = 0.000f;
	DirectX::XMFLOAT4X4 characterLightViewProjection{};

	// パーティクル
	std::unique_ptr<Compute_Particle> particleManager;

	// コリジョンマネージャー
	CollisionManager collisonManager;
	bool showDebugSphere = false;

	// エフェクトエディター関係
	std::unique_ptr<EffectEditor> effectEditor;
	std::string effectName;
	bool showEffectEditor = true;

	// UI関係
	UIEditor uiEditor;
	UICanvas uiCanvas;
	PlayerUI playerUI;
	EnemyUI enemyUI;
	bool showUIEdlitor = true;

	UIElement* fade = nullptr;

	PauseMenu pauseMenu;
	RetryMenu retryMenu;

	// 演出フラグ
	bool isFadeing = false;
	bool isPaused = false;
	bool playerDead = false;
	bool deathFadeStarted = false;
	bool isRetry = false;
	bool reBuild = false;
	bool toTitle = false;

	// クリア・死亡演出
	float clearWait = 10.0f;			// クリア演出の時間
	float deathWait = 6.0f;				// 死亡演出の時間
	float enemyDissolveTimeing = 0.0f;	// 敵が消える時間
	float enemyDissolveSpeed = 0.25f;	// 敵が消える速度
	float gameplayEffectScale = 1.0f;	// ゲーム世界の再生速度

	int   shotIndex = 0;     // 今何番目のショットか
	float shotTimer = 0.0f;  // そのショットに入ってから何秒たったか
	std::vector<CameraShot> winShots;
	std::vector<CameraShot> loseShots;

	// リムライト
	DirectX::XMFLOAT3 playerRimlightColor = { 0.26f, 0.21f, 0.21f };
	float playerLightWidth = 3.0f;
	DirectX::XMFLOAT3 enemyRimlightColor = { 1, 0.98f, 0.49f };
	float enemyLightWidth = 3.0f;

	// ----- デバック機能 -----
	bool isDebugPaused		= false;	// 一時停止中か
	bool stepNextFrame		= false;	// 1フレームだけ進めるか
	bool wasF5DownLastFrame = false;	// F5キーを押したか
	bool wasF6DownLastFrame = false;	// F6キーを押したか
	float timeScale			= 1.0f;		// 1.0が通常、0.1が10倍スロー
	float baseTimeScale		= 1.0f;		// 基準の再生速度
	bool showDebugPrimitive = false;	// デバックプリミティブの描画のONとOFF
	bool showDebugOption	= true;		// デバックGUIを表示するか
	bool invertY			= false;	// カメラの操作反転
	bool showModel			= true;		// モデルを表示するか
	bool showUI				= true;		// UIを表示するか
	int changeEnemyStageTime = -1.0f;    // 第2形態移行した時間
};