#include "SceneGame.h"

// システム
#include "System/Graphic/Graphics.h"
#include "System/Audio/Audio.h"
#include "System/Effect/EffectManager.h"
#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h"
#include "System/Core/Input/Input.h"
#include "System/UI/Dialog/Dialog.h"

// ゲームオブジェクト
#include "GamePlay/Session/GameSession.h"

// シーン
#include "Gameplay/Scene/Manager/SceneManager.h"
#include "GamePlay/Scene/scene/Load/SceneLoad.h"
#include "GamePlay/Scene/scene/Result/SceneResult.h"
#include "GamePlay/Scene/scene/Build/SceneBuild.h"
#include "GamePlay/Scene/scene/Title/SceneTitle.h"

// カメラ
#include "Gameplay/Object/Camera/Camera.h"
#include "GamePlay/Object/CameraShake/CameraShake.h"

// 当たり判定
#include "GamePlay/Object/Collision/Collision.h"

#include "GamePlay/Object/Character/Player/Player.h"
#include "GamePlay/Object/Magic/MagicType/InterceptMagic/DrainOrbManager.h"

#include <imgui.h>
#include <fstream>

// 初期化
void SceneGame::Initialize()
{
	ID3D11Device* device = Graphics::Instance().GetDevice();
	float screenWidth = Graphics::Instance().GetScreenWidth();
	float screenHeight = Graphics::Instance().GetScreenHeight();

	// カメラ取得
	Camera& camera = CameraManager::Instance().GetMainCamera();

	// カメラ設定
	camera.SetPerspectiveFov(
		DirectX::XMConvertToRadians(45),	// 画角
		screenWidth / screenHeight,			// 画面アスペクト比
		0.1f,								// ニアクリップ
		1500.0f								// ファークリップ
	);
	camera.SetLookAt(
		{ 0, 10, 10 },		// 視点
		{ 0, 0, 0 },		// 注視点
		{ 0, 1, 0 }			// 上ベクトル
	);

	// ゲーム用のカメラを初期化
	gameCamera = std::make_unique<GameCamera>();
	gameCamera->SetRange(cameraRange);
	gameCamera->SetAngle({ 0.4, 0.0, 0.0 });

	// デバック用のカメラを初期化
	debugCamera = std::make_unique<DebugCamera>();
	debugCamera->SyncCameraToController(camera);

	// ステージ初期化
	stage = std::make_unique<Stage>();

	// プレイヤー初期化
	Player& player = Player::Instance();
	player.Initialize();

	// エネミー初期化
	enemy = std::make_unique<Enemy>();
	enemy->Initialize();

	player.SetEnemy(enemy.get());
	player.GetLockOnSystem().Initialize(&player, enemy.get());

	player.SetStage(stage.get());
	enemy->SetStage(stage.get());

	sceneRender.Initialize();

	// ライト設定
	playerLight.color = { 1, 1, 1 };   // 白色
	playerLight.intensity = 1.0f;
	playerLight.range = 20.0f;

	enemyLight.color = { 1, 1, 1 }; // 黄色
	enemyLight.intensity = 5.0f;
	enemyLight.range = 20.0f;

	// キャラクターの影の設定
	characterShadowAttenuation = 0;
	characterShadowBias = 0.000f;

	Load("Data/Model/Json/Material/Player/player_material.json", &player);

	// エフェクトエディター初期化
	effectEditor = std::make_unique<EffectEditor>();
	effectEditor->Initialize(device);

	// UIエディター初期化
	uiEditor.Initialize(device);
	uiCanvas.Initialize(device);
	uiCanvas.Load("Data/Json/UI/SceneGame.json");
	playerUI.Initialize(uiCanvas);
	enemyUI.Initialize(uiCanvas);

	// フェードを探す
	fade = uiCanvas.Find("fade");

	// ゲームの初期化をする
	GameSession::Instance().ResetRun();
	isFadeing = false;
	playerDead = false;
	isRetry = false;
	reBuild = false;
	toTitle = false;

	// 演出の初期化
	winShots = {
		{enemy.get(), 3.0f, 8.0f, 15.0f, 20.0f},  // 0: 敵（スロー）
		{&player,     3.0f, 8.0f, 15.0f, 20.0f},  // 1: プレイヤー（スロー）
		{enemy.get(), 5.0f, 8.0f, 15.0f, 0.0f},   // 2: 敵（消えきるまで。秒数は使わない）
	};
	loseShots = {
		{&player,     6.0f, 8.0f, 15.0f, 20.0f},
		{enemy.get(), 3.0f, 8.0f, 15.0f, 20.0f},
		{&player,     5.0f, 8.0f, 15.0f, 0.0f},
	};

	clearWait = 0.0f;
	for (CameraShot s : winShots) clearWait += s.duration;
	deathWait = 0.0f;
	for (const CameraShot& s : loseShots) deathWait += s.duration;

	// 敵が消え始めるのは「1つ目のショット（敵を映すカット）が終わったとき」
	enemy->SetDissolveSpeedMultiplier(enemyDissolveSpeed);
	enemy->SetDissolveDelay(0.0f);   // 消え始めは StartDissolve で指示するから待ち時間は 0
}

// 終了化
void SceneGame::Finalize()
{
	Player& player = Player::Instance();
	player.SetStage(stage.get());
	enemy->SetStage(stage.get());
	CameraShakeManager::Instance().Clear();
	player.Finalize();
	CustomEffectManager::Instance().StopAll();
	DrainOrbManager::Instance().Clear();
}

// 更新処理
void SceneGame::Update(float elapsedTime)
{
	// インスタンス取得
	Camera& camera = CameraManager::Instance().GetMainCamera();
	GamePad& gamePad = Input::Instance().GetGamePad();
	GameSession& session = GameSession::Instance();
	Player& player = Player::Instance();
	LightManager& lightManager = sceneRender.GetLightManager();

	float delta = elapsedTime * timeScale * gameplayEffectScale;
	bool gameEnd = (session.isCleared || player.GetStatus().isDead);

	if (gameEnd)
	{
		for (auto& e : uiCanvas.GetElements())
		{
			if (e->name != "fade") e->visible = false;
		}
	}

	// フェード
	if (gameEnd && !isFadeing)
	{
		// 敵とプレイヤーを映してる間だけスロー
		gameplayEffectScale = (shotIndex < 2) ? 0.1f : 1.0f;

		// クリア演出が終わったらフェード→シーン遷移
		clearWait -= elapsedTime;

		// 全部のショットが終わって自分に戻ったらフェード		
		if (shotIndex >= (int)winShots.size())
		{
			// フェードを再生する
			uiCanvas.Play(fade);
			isFadeing = true;
			sceneRender.SetRadislBlur(false);
		}
	}

	// フェードが終わったらシーン遷移
	if (isFadeing)
	{
		uiCanvas.Update(delta);
		if (!uiCanvas.IsPlaying(fade))
		{
			if (session.isCleared)
			{
				SceneManager::Instance().ChangeScene(new SceneLoad(new SceneResult));
			}
			else if (isRetry)
			{
				isRetry = false;
				SceneManager::Instance().ChangeScene(new SceneLoad(new SceneGame));
			}
			else if (reBuild)
			{
				reBuild = false;
				SceneManager::Instance().ChangeScene(new SceneLoad(new SceneBuild));
			}
			else if(toTitle)
			{
				toTitle = false;
				SceneManager::Instance().ChangeScene(new SceneLoad(new SceneTitle));
			}
		}
	}

	// ポーズ画面
	if (isPaused)
	{
		switch (pauseMenu.Update(elapsedTime))
		{
		case PauseMenu::Result::Resume:
			isPaused = false;

			break;
		case PauseMenu::Result::ToTitle:
			uiCanvas.Play(fade);
			toTitle = true;
			isFadeing = true;

			break;
		}

		return;
	}

	// リトライ画面を表示
	if (playerDead)
	{
		// 死亡演出を見せる待ち時間
		if (shotIndex < (int)loseShots.size())
		{
			deathWait -= elapsedTime;
		}
		else
		{
			// フェード開始とメニュー初期化は1回だけ
			if (!deathFadeStarted)
			{
				uiCanvas.Play(fade);
				retryMenu.Initialize();
				deathFadeStarted = true;
			}

			uiCanvas.Update(elapsedTime);

			// フェードが終わったらメニュー操作
			if (!uiCanvas.IsPlaying(fade))
			{
				switch (retryMenu.Update(elapsedTime))
				{
				case RetryMenu::Retry::Retry:
					SceneManager::Instance().ChangeScene(new SceneLoad(new SceneGame));
					return;

				case RetryMenu::Retry::ReBuild:
					SceneManager::Instance().ChangeScene(new SceneLoad(new SceneBuild));
					return;

				case RetryMenu::Retry::ToTitle:
					SceneManager::Instance().ChangeScene(new SceneLoad(new SceneTitle));
					return;
				}
			}
			return;
		}
	}

	// スタートボタンでポーズ画面
	if (gamePad.GetButtonDown() & GamePad::BTN_START)
	{
		isPaused = true;
		pauseMenu.Initialize();
	}

	// プレイヤーが死んだら
	if (player.GetStatus().isDead)
	{
		playerDead = true;
	}

	// --- キー入力：F5/F6 のエッジ検出（押下の立ち上がり） ---
	{
		// F5: 一時停止トグル
		bool f5Down = (GetAsyncKeyState(VK_F5) & 0x8000) != 0;
		if (f5Down && !wasF5DownLastFrame)
		{
			isDebugPaused = !isDebugPaused;
		}
		wasF5DownLastFrame = f5Down;

		// F6: ポーズ中に1フレーム進める
		bool f6Down = (GetAsyncKeyState(VK_F6) & 0x8000) != 0;
		if (f6Down && !wasF6DownLastFrame)
		{
			if (isDebugPaused)
			{
				stepNextFrame = true;
			}
		}
		wasF6DownLastFrame = f6Down;
	}

	// --- デバッグ用の更新制御 ---
	bool shouldUpdate = !isDebugPaused || stepNextFrame;
	stepNextFrame = false; // 1フレーム送りのフラグはすぐに折る

	// GUIの操作でゲーム用とデバック用のカメラを切り替え
	if (cameraMode == CameraMode::Game)
	{
		// ゲーム用のカメラ更新
		DirectX::XMFLOAT3 target = player.GetPosition();

		int shotCount = (int)((session.isCleared) ? winShots.size() : loseShots.size());
		bool isPlaying = (session.isCleared || player.GetStatus().isDead) && shotIndex < shotCount;
		gameCamera->SetCinematic(isPlaying);

		if (isPlaying)
		{
			UpdateFinishCamera(elapsedTime);
		}
		else
		{
			target.y += 1.2f;
			gameCamera->SetTarget(target);
			gameCamera->SetRange(10.0f);   // 普段の距離に戻す
		}

		CameraShakeManager::Instance().Update(elapsedTime);
		gameCamera->Update(elapsedTime, stage->GetTriangles(), stage->GetAreas());
	}
	else
	{
		// デバック用のカメラ更新
		debugCamera->Update();
		debugCamera->SyncControllerToCamera(camera);
	}

	// クリア演出開始
	if (!session.isCleared)
	{
		// 時間を進める
		session.clearTime += elapsedTime;
	}

	if (shouldUpdate)
	{
		// ステージ更新
		stage->Update(delta);

		// プレイヤー更新
		player.Update(delta);

		// エネミー更新
		enemy->Update(delta);

		// キャラクターについてくるライト
		lightManager.ClearFrameLights();
		{
			DirectX::XMFLOAT3 pos = player.GetPosition();
			float yaw = player.GetAngle().y;

			float forntX = sinf(yaw);
			float forntZ = cosf(yaw);

			playerLight.position = { pos.x + playerLightPos.x * forntX, pos.y + playerLightPos.y, pos.z + playerLightPos.z * forntZ };
			lightManager.AddFramePointLight(playerLight);
		}
		{
			DirectX::XMFLOAT3 pos = enemy->GetPosition();
			float yaw = enemy->GetAngle().y;

			float forntX = sinf(yaw);
			float forntZ = cosf(yaw);

			enemyLight.position = { pos.x + enemyLightPos.x * forntX, pos.y + enemyLightPos.y, pos.z + enemyLightPos.z * forntZ };
			lightManager.AddFramePointLight(enemyLight);
		}

		// 当たり判定更新
		collisonManager.Update(player, *enemy, *stage);

		DrainOrbManager::Instance().Update(delta);

		// デバック表示のON/OFFを切り替える関数
		ShowDebugSwitch();

		// エフェクトエディターの更新
		effectEditor->Update(Graphics::Instance().GetDeviceContext(), delta);
		effectEditor->CollectLights(lightManager);

		// エフェクト更新処理 
		EffectManager::Instance().Update(delta);

		// 自作エフェクトマネージャ更新
		CustomEffectManager::Instance().Update(delta);
		CustomEffectManager::Instance().CollectLights(lightManager);

		// プレイヤーのUI更新
		playerUI.Update(Player::Instance().GetStatus());

		// クロスヘア更新
		playerUI.UpdateCrosshair(elapsedTime, player.GetLockOnSystem(), camera);

		// 敵のUI更新
		enemyUI.Update(enemy.get()->GetStatus());

		// UIエディターの更新
		uiEditor.Update(delta);

		sceneRender.SetRadislBlur(player.GetStatus().isBoost);
		sceneRender.Update(elapsedTime);
	}
}

// 描画処理
void SceneGame::Render()
{
	ID3D11DeviceContext* dc = Graphics::Instance().GetDeviceContext();
	RenderState* renderState = Graphics::Instance().GetRenderState();
	ModelRenderer* modelRenderer = Graphics::Instance().GetModelRenderer();
	ShapeRenderer* shapeRenderer = Graphics::Instance().GetShapeRenderer();

	// レンダーステート設定
	dc->OMSetBlendState(renderState->GetBlendState(BlendState::Opaque), nullptr, 0xFFFFFFFF);
	dc->OMSetDepthStencilState(renderState->GetDepthStencilState(DepthState::TestAndWrite), 0);
	dc->RSSetState(renderState->GetRasterizerState(RasterizerState::SolidCullBack));

	// カメラ取得
	Camera& camera = CameraManager::Instance().GetMainCamera();

	// プレイヤーを取得
	Player& player = Player::Instance();

	// シャドウマップ取得
	Graphics& graphics = Graphics::Instance();
	ShadowMap* shadowMap = graphics.GetStageShadowMap();
	ShadowMap* characterShadowMap = graphics.GetCharacterShadowMap();

	sceneRender.RenderStageShadow(stage->GetVolumeMin(), stage->GetVolumeMax(),
		[&](const RenderContext& src) {
			ModelRenderer* mr = Graphics::Instance().GetModelRenderer();
			stage->Render(src, mr);
			mr->Render(src);
		});

	// 描画コンテキスト設定
	RenderContext rc;
	rc.deviceContext = dc;
	rc.renderState = renderState;
	rc.camera = &camera;

	sceneRender.SetupRenderContext(rc);
	rc.isShadowPass = false;

	RenderCharacterShadowMap();
	ShadowMapData characterShadowData;
	characterShadowData.shadowMap = characterShadowMap->GetShaderResourceView();
	characterShadowData.shadowSampler = characterShadowMap->GetSamplerState();
	characterShadowData.lightViewProjection = characterLightViewProjection;
	characterShadowData.shadowColor = DirectX::XMFLOAT4(0, 0, 0, 0.1);
	characterShadowData.shadowBias = characterShadowBias;
	characterShadowData.shadowAttenuation = characterShadowAttenuation;
	rc.characterShadowMapData = &characterShadowData;


	// デバック描画
	{
		bool showPlayerWeapon = false;

		// アニメーションリストを取得し、空でなければ処理する！
		const auto& animations = player.GetAnimSequence().GetAnimations();
		if (!animations.empty())
		{
			for (const auto& data : animations) {
				if (data.name == player.GetCurrentState()) {
					for (const auto& r : data.ranges) {
						if (r.isHitBox && player.GetAnimSequence().GetRange(r.name)) {
							showPlayerWeapon = true;
							break;
						}
					}
					break;
				}
			}
		}

		if (showModel)
		{
			player.RenderDebugPrimitive(shapeRenderer);
			enemy->RenderDebugPrimitive(shapeRenderer);
			stage->RenderDebugPrimitive(shapeRenderer);
			CameraShakeManager::Instance().RenderDebugPrimitive(shapeRenderer);
			rc.lightManager->RenderDebugPrimitive(shapeRenderer);
		}
	}

	// 3Dモデル描画
	{
		sceneRender.BeginScene(rc);
		// ===== モデル =====
		if (showModel)
		{
			stage->Render(rc, modelRenderer); // ステージ描画
			player.Render(rc, modelRenderer); // プレイヤー描画
			enemy->Render(rc, modelRenderer); // エネミー描画		
		}

		// 全モデル描画
		modelRenderer->Render(rc); 


		// ===== シェーダー =====
		
		sceneRender.SkyRender(rc);

		// エフェクト描画 (Effekseer)
		EffectManager::Instance().Render(camera.GetView(), camera.GetProjection());

		sceneRender.RenderEffect(rc, [&]() {
			// エフェクト描画 (自作エフェクトエディター)
			effectEditor->Render(rc, modelRenderer);
			effectEditor->RenderMeshVFX(modelRenderer);

			// エフェクト描画 (ゲーム実行時)
			CustomEffectManager::Instance().Render(rc);
			CustomEffectManager::Instance().RenderMeshVFX(modelRenderer);
		});


		// 歪み
		sceneRender.RenderDistortion(rc, [&]() {
			effectEditor->RenderDistortion(modelRenderer);
			CustomEffectManager::Instance().RenderDistortion(modelRenderer);
		});

		// シェイプ描画
		if (showDebugPrimitive)
		{
			shapeRenderer->Render(dc, camera.GetView(), camera.GetProjection());
		}

		sceneRender.EndScene(rc);
		sceneRender.Present(rc);
	}

	// 2Dスプライト描画
	{
		// GUIで表示クリア・死亡していないとき表示
		if (showUI)
		{
			uiEditor.Render(dc);
			if (isPaused)
			{
				pauseMenu.Render();
			}
			else
			{
				// フェードを含むUIは常に描画する
				uiCanvas.Render(dc);

				// リトライメニューはフェードが終わってから出す
				if (playerDead && deathFadeStarted && !uiCanvas.IsPlaying(fade))
				{
					retryMenu.Render();
				}
			}
		}
	}
}

// キャラクターの影
void SceneGame::RenderCharacterShadowMap()
{
	ID3D11DeviceContext* dc = Graphics::Instance().GetDeviceContext();
	RenderState* renderState = Graphics::Instance().GetRenderState();
	ModelRenderer* modelRenderer = Graphics::Instance().GetModelRenderer();
	Camera& camera = CameraManager::Instance().GetMainCamera();
	Graphics& graphics = Graphics::Instance();
	ShadowMap* shadowMap = graphics.GetCharacterShadowMap();
	LightManager& lightManager = sceneRender.GetLightManager();

	// プレイヤーを取得
	Player& player = Player::Instance();

	// レンダーステート設定
	dc->OMSetDepthStencilState(renderState->GetDepthStencilState(DepthState::TestAndWrite), 0);
	dc->OMSetBlendState(renderState->GetBlendState(BlendState::Opaque), nullptr, 0xFFFFFFFF);
	dc->RSSetState(renderState->GetRasterizerState(RasterizerState::SolidCullBack));

	// 描画コンテキスト設定
	RenderContext rc;
	rc.deviceContext = dc;
	rc.renderState = renderState;
	rc.camera = &camera;
	rc.lightManager = &lightManager;
	rc.isShadowPass = true;

	//１カメラをライトから見た情報に変更
	{
		// 最初のカメラの情報を保存する
		camera.SaveCamera();

		// キャラ2体を囲む球を出す
		DirectX::XMFLOAT3 pPos = player.GetPosition();
		DirectX::XMFLOAT3 ePos = enemy->GetPosition();

		DirectX::XMVECTOR Ppos = DirectX::XMLoadFloat3(&pPos);
		DirectX::XMVECTOR Epos = DirectX::XMLoadFloat3(&ePos);

		// 2点の中間点を足元から身体の半分の高さまで上げる
		const float characterHeight = 2.0f; // おそらくキャラの全長
		const float margin = 1.5f; // 武器や手がはみ出すぶん
		DirectX::XMVECTOR Center = DirectX::XMVectorScale(DirectX::XMVectorAdd(Ppos, Epos), 0.5f);
		Center = DirectX::XMVectorAdd(Center, DirectX::XMVectorSet(0, characterHeight * 0.5f, 0, 0));

		float halfDist = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(Ppos, Epos))) * 0.5f;
		float charaRadius = halfDist + characterHeight + margin;

		// ライト方向を取得
		DirectX::XMFLOAT3 lightDir = lightManager.GetDirectionalLight().direction;

		// 奥行きはステージの半径を使う（理由は下に書きます）
		float depth = sceneRender.GetStageRadius();   // ステージ用パスで出している radius

		DirectX::XMVECTOR L = DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&lightDir));
		DirectX::XMFLOAT3 lightPos, lightTarget;
		DirectX::XMStoreFloat3(&lightPos, DirectX::XMVectorSubtract(Center, DirectX::XMVectorScale(L, depth)));
		DirectX::XMStoreFloat3(&lightTarget, Center);

camera.SetLookAt(lightPos, lightTarget, { 0, 1, 0 });
camera.SetOrthographic(
	charaRadius * 2.0f,   // 横幅：キャラだけ
	charaRadius * 2.0f,   // 高さ：キャラだけ
	0.0f,
	depth * 2.0f          // 奥行き：ステージの反対側まで
);
DirectX::XMFLOAT3 lightEyeUp = { 0, 1, 0 }; // 上方向を向く

DirectX::XMFLOAT4X4 view = camera.GetView();
DirectX::XMFLOAT4X4 projaection = camera.GetProjection();
DirectX::XMMATRIX V = DirectX::XMLoadFloat4x4(&view);
DirectX::XMMATRIX P = DirectX::XMLoadFloat4x4(&projaection);

// ライトビュープロジェクション行列を計算して保存
// シャドウマップ用の情報に入れる
DirectX::XMMATRIX lightViewProjection_M = DirectX::XMMatrixMultiply(V, P);
DirectX::XMStoreFloat4x4(&characterLightViewProjection, lightViewProjection_M);
	}

	shadowMap->Active(dc);
	{
		// プレイヤー描画
		player.Render(rc, modelRenderer);

		// エネミー描画
		enemy->Render(rc, modelRenderer);

		// 全モデル描画
		modelRenderer->Render(rc);
	}
	shadowMap->Deactive(dc);

	//２変更したカメラの情報を元に戻すこと
	camera.ResetCamera();
}

// GUI描画
void SceneGame::DrawGUI()
{
	Graphics& graphics = Graphics::Instance();
	ShadowMap* characterShadowMap = graphics.GetCharacterShadowMap();
	RenderContext rc;

	Player& player = Player::Instance();

	// デバック用の便利機能のON/Off
	if (showDebugOption)
	{
		ImGui::Begin(u8"デバック");
		{
			// 一時停止ボタン
			if (isDebugPaused) {
				if (ImGui::Button(u8"再開 (F5)")) isDebugPaused = false;
			}
			else {
				if (ImGui::Button(u8"一時停止 (F5)")) isDebugPaused = true;
			}
			ImGui::SameLine();

			// 1フレーム送りボタン（ポーズ中のみ有効）
			if (!isDebugPaused)
			{
				// ポーズ中じゃない時は、見た目をグレー（無効っぽく）にする
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.3f, 0.3f, 0.3f, 0.5f));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.3f, 0.3f, 0.5f));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.3f, 0.3f, 0.3f, 0.5f));
			}

			if (ImGui::Button(u8"1フレーム進める (F6)")) {
				// ポーズ中のみ処理を受け付ける
				if (isDebugPaused) {
					stepNextFrame = true;
				}
			}

			if (!isDebugPaused)
			{
				// 色の設定を元に戻す
				ImGui::PopStyleColor(3);
			}

			ImGui::Separator();
			ImGui::Text(u8"再生速度");

			// 0.01 (ほぼ停止) から 1.0 (通常) までのスライダー
			ImGui::SliderFloat(u8"再生スケール", &timeScale, 0.01f, 3.0f, "%.2f");

			if (ImGui::Button(u8"再生時間を元に戻す")) {
				timeScale = 1.0f;
			}

			if (ImGui::Button(u8"シーンゲームを作り直す"))
			{
				SceneManager::Instance().ChangeScene(new SceneLoad(new SceneGame));
			}

			ImGui::DragFloat(u8"ゲーム時間", &GameSession::Instance().clearTime, 0.01f);

			float enemyMaxHP = enemy->GetStatus().maxHp;
			float enemyCurrentHP = enemy->GetStatus().currentHp;
			float rate = enemyCurrentHP / enemyMaxHP;
			// 7割以下で、まだ記録していなければ記録する
			if (rate <= 0.7f && changeEnemyStageTime == -1)
			{
				changeEnemyStageTime = static_cast<int>(GameSession::Instance().clearTime);
			}

			// 記録済みなら表示する
			if (changeEnemyStageTime != -1)
			{
				int minutes = changeEnemyStageTime / 60;
				int seconds = changeEnemyStageTime % 60;

				ImGui::Text(u8"第2形態移行時間：%d:%02d", minutes, seconds);
			}
		}
		ImGui::End();

		ImGui::Begin(u8"カメラ");
		{
			if (ImGui::Checkbox(u8"Y軸反転", &invertY))
			{
				gameCamera->SetInvertY(invertY);
			}
			ImGui::Separator();

			// モード切り替え用のラジオボタン
			int mode = static_cast<int>(cameraMode);
			if (ImGui::RadioButton(u8"ゲームカメラ (サードパーソン)", &mode, 0)) {
				cameraMode = CameraMode::Game;
			}
			ImGui::SameLine();

			if (ImGui::RadioButton(u8"デバックカメラ (フリーカメラ)", &mode, 1)) {
				cameraMode = CameraMode::Debug;
				// 切り替えた瞬間に現在のカメラ位置をデバッグ用カメラに同期させる
				debugCamera->SyncCameraToController(CameraManager::Instance().GetMainCamera());
			}
			ImGui::Separator();

			if (cameraMode == CameraMode::Game)
			{
				gameCamera->DrawGUI();
			}
		}
		ImGui::End();

		ImGui::Begin(u8"シェーダー");
		{

			if (ImGui::CollapsingHeader(u8"キャラクターのライト"))
			{
				ImGui::Checkbox(u8"プレイヤー有効", &playerLight.enabled);
				ImGui::ColorEdit3(u8"プレイヤー色", &playerLight.color.x);
				ImGui::DragFloat(u8"プレイヤー強さ", &playerLight.intensity, 0.05f, 0.0f, 50.0f);
				ImGui::DragFloat(u8"プレイヤー範囲", &playerLight.range, 0.05f, 0.1f, 30.0f);
				ImGui::DragFloat3(u8"プレイヤーライトの位置", &playerLightPos.x, 0.01f);
				ImGui::Separator();
				ImGui::Checkbox(u8"エネミー有効", &enemyLight.enabled);
				ImGui::ColorEdit3(u8"エネミー色", &enemyLight.color.x);
				ImGui::DragFloat(u8"エネミー強さ", &enemyLight.intensity, 0.05f, 0.0f, 50.0f);
				ImGui::DragFloat(u8"エネミー範囲", &enemyLight.range, 0.05f, 0.1f, 30.0f);
				ImGui::DragFloat3(u8"エネミーライトの位置", &enemyLightPos.x, 0.01f);
			}

			if (ImGui::CollapsingHeader(u8"キャラクターのリムライト"))
			{
				ImGui::ColorEdit3(u8"プレイヤーのリムライトの色", &playerRimlightColor.x);
				ImGui::DragFloat(u8"プレイヤーのライトの幅", &playerLightWidth, 0.01f);
				DirectX::XMFLOAT4 playerRimlight = { playerRimlightColor.x, playerRimlightColor.y, playerRimlightColor.z, playerLightWidth };
				player.SetRimlight(playerRimlight);
				ImGui::Separator();

				ImGui::ColorEdit3(u8"エネミーのリムライトの色", &enemyRimlightColor.x);
				ImGui::DragFloat(u8"エネミーのライトの幅", &enemyLightWidth, 0.01f);
				DirectX::XMFLOAT4 enemyRimlight = { enemyRimlightColor.x, enemyRimlightColor.y, enemyRimlightColor.z, enemyLightWidth };
				enemy->SetRimlight(enemyRimlight);
			}

			if (ImGui::CollapsingHeader(u8"シャドウマップ"))
			{
				if (ImGui::CollapsingHeader(u8"キャラクター用"))
				{
					ImGui::DragFloat(u8"影の減衰##character", &characterShadowAttenuation, 0.001f, 0.0f, 1.0f);
					ImGui::DragFloat(u8"シャドウバイアス##character", &characterShadowBias, 0.001f, 0.0f, 1.0f);

					ImGui::Text(u8"テクスチャ##character");
					ImGui::Image(characterShadowMap->GetShaderResourceView(), { 256, 256 }, { 0, 0 }, { 1, 1 }, { 1, 1, 1, 1 });
				}
			}

			sceneRender.DrawGUI();

			ImGui::Separator();
			ImGui::Text(u8"---- マテリアル リアルタイム編集 ----");

			// 日本語ラベルでモデルごとのマテリアルエディタを呼び出す
			DrawModelMaterialEditor(u8"プレイヤー：服・髪のマテリアル", &player);
			DrawModelMaterialEditor(u8"敵：体・鎧のマテリアル", enemy.get());
		}
		ImGui::End();

		ImGui::Begin(u8"クリア演出");
		ImGui::DragFloat(u8"クリア演出の見せる時間", &clearWait, 0.1f);
		ImGui::DragFloat(u8"死亡演出の見せる時間", &deathWait, 0.1f);
		ImGui::DragFloat(u8"敵の消える速度", &enemyDissolveSpeed, 0.1f);
		ImGui::DragFloat(u8"敵の消え始める時間", &enemyDissolveTimeing, 0.1f);
		ImGui::End();

		ImGui::Begin(u8"表示");
		if (ImGui::Button(u8"モデル全非表示"))
		{
			showModel = !showModel;
		}
		if (ImGui::Button(u8"UI全非表示"))
		{
			showUI = !showUI;
		}
		ImGui::End();

	}

	// エフェクトエディターの表示
	if (showEffectEditor)
	{
		effectEditor->DrawGUI();
	}
	if (showUIEdlitor)
	{
		uiEditor.DrawGUI();
	}

	player.DrawGUI();
	enemy->DrawGUI();
	stage->DrawGUI();
}

void SceneGame::DrawModelMaterialEditor(const char* label, Character* character)
{
	if (!character) return;

	// 親クラスのポインタ経由で、相手が誰であれモデルを取得する
	auto model = character->GetModel();
	if (!model) return; // モデルを持っていないキャラなら何もしない

	// 共通のマテリアル編集スライダー描画ロジック
	if (ImGui::CollapsingHeader(label))
	{
		auto& materials = model->GetMaterials();

		// 保存・読み込みボタン
		if (ImGui::Button(u8"保存"))
		{
			char path[MAX_PATH] = "";
			if (Dialog::SaveFileName(
				path,
				MAX_PATH,
				"JSON Files\0*.json\0\0",
				"マテリアルを保存",
				"json") == DialogResult::OK)
			{
				Save(path, character);
			}
		}
		ImGui::SameLine();
		if (ImGui::Button(u8"読み込み"))
		{
			char path[MAX_PATH] = "";
			if (Dialog::OpenFileName(
				path,
				MAX_PATH,
				"JSON Files\0*.json\0\0",
				"マテリアルを読み込む") == DialogResult::OK)
			{
				Load(path, character);
			}
		}

		// 各マテリアルごとの編集スライダー
		for (size_t i = 0; i < materials.size(); ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			ImGui::Text(u8"マテリアル: %s", materials[i].name.c_str());
			ImGui::DragFloat(u8"粗さ", &materials[i].adjustRoughness, 0.1f, -1.0f, 1.0f);
			ImGui::DragFloat(u8"金属度", &materials[i].adjustMetalness, 0.1f, -1.0f, 1.0f);
			ImGui::PopID();
		}
	}
}

void SceneGame::Save(const std::string& path, Character* character)
{
	auto model = character->GetModel();
	if (!model) return;

	nlohmann::json j;
	auto& materials = model->GetMaterials();

	for (auto& mat : materials)
	{
		nlohmann::json entry;
		entry["name"] = mat.name;
		entry["roughness"] = mat.adjustRoughness;
		entry["metalness"] = mat.adjustMetalness;
		j["materials"].push_back(entry);
	}

	std::ofstream file(path);
	file << j.dump(4);
}
void SceneGame::Load(const std::string& path, Character* character)
{
	std::ifstream file(path);
	if (!file.is_open()) return;

	nlohmann::json j = nlohmann::json::parse(file);

	auto model = character->GetModel();
	auto& materials = model->GetMaterials();

	for (auto& entry : j["materials"])
	{
		std::string name = entry["name"];
		// マテリアル名でマッチングして値を上書き
		for (auto& mat : materials)
		{
			if (mat.name == name)
			{
				mat.adjustRoughness = entry["roughness"];
				mat.adjustMetalness = entry["metalness"];
				break;
			}
		}
	}
}

// 画面比率修正関数
void SceneGame::OnResize(float width, float height)
{
	sceneRender.OnResize(width, height);
}

// デバック表示のON/OFFを切り替える関数
void SceneGame::ShowDebugSwitch()
{
	// F2でデバックの便利機能の表示をON/OFF
	static bool wasF2DownLastFrame = false;
	bool f2Down = (GetAsyncKeyState(VK_F2) & 0x8000) != 0;
	if (f2Down && !wasF2DownLastFrame) {
		showDebugOption = !showDebugOption;
	}
	wasF2DownLastFrame = f2Down;

	// F7でデバッグプリミティブの表示のON/OFF
	static bool wasF7DownLastFrame = false;
	bool f7Down = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
	if (f7Down && !wasF7DownLastFrame) {
		showDebugPrimitive = !showDebugPrimitive;
	}
	wasF7DownLastFrame = f7Down;

	// F10でエフェクトエディターとUIエディターの表示のON/OFF
	static bool wasF10DownLastFrame = false;
	bool f10Down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
	if (f10Down && !wasF10DownLastFrame) {
		showEffectEditor = !showEffectEditor;
		showUIEdlitor = !showUIEdlitor;
	}
	wasF10DownLastFrame = f10Down;
}

// ショットを順番に再生する関数
void SceneGame::UpdateFinishCamera(float elapsedTime)
{
	Player& player = Player::Instance();

	// 勝ち負けで順番を変える
	std::vector<CameraShot> shots = GameSession::Instance().isCleared ? winShots : loseShots;

	// 全部再生し終わったら何もしない
	if (shotIndex >= (int)shots.size()) return;

	const CameraShot& shot = shots[shotIndex];

	// カメラ対象を変更する
	DirectX::XMFLOAT3 target = shot.target->GetPosition();
	gameCamera->SetTarget(target);
	gameCamera->SetRange(shot.range);

	// キャラの正面を基準にする
	float baseYaw = shot.target->GetAngle().y + DirectX::XM_PI;

	// 右前から入って右へ流れる
	constexpr float startYaw = DirectX::XMConvertToRadians(35.0f); // 正面からどれだけずらして始めるか

	// カメラの角度(縦は固定で横は時間で回す)
	float pitch = DirectX::XMConvertToRadians(shot.pitch);
	float yaw = baseYaw + startYaw + DirectX::XMConvertToRadians(shot.yawSpeed) * shotTimer;
	gameCamera->SetAngle({ pitch, yaw, 0.0f });

	// 敵の場合
	bool isCleared = GameSession::Instance().isCleared;
	bool isLast = (shotIndex == (int)shots.size() - 1);

	// プレイヤーが死んだとき
	bool isDead = player.GetStatus().isDead;
	if (isDead && isLast && shotTimer == 0)
	{
		player.StartDissolve();
	}

	if (shotTimer == 0.0f)
	{
		// 補間せずに切り返る
		gameCamera->SnapTo(target, shot.range);
	}

	// 時間が来たら次のショットへ移る
	shotTimer += elapsedTime;

	// 最後のショットは消えたら終わり、それ以外は時間で次
	bool next = isLast
		? (isCleared ? enemy->IsDissolveFinished() : player.IsDissolveFinished())
		: (shotTimer > shot.duration);

	if (next)
	{
		shotIndex++;
		shotTimer = 0.0f;
	}
}
