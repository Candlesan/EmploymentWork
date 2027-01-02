#include "Stardust.h"

// ゲーム
#include "GamePlay/Object/Character/Character.h"
#include "GamePlay/Object/Magic/MagicProjectile.h"

// システム
#include "System/Effect/EffectManager.h" 

#include <imgui.h>


// 初期化
void Stardust::Initialize()
{
	auto& effectManager = CustomEffectManager::Instance();
	effectManager.LoadEffectConfig("StarDustSpawn", "Data/Json/Effect/StarDustSpawn.json");
	effectManager.LoadEffectConfig("StarDustShot", "Data/Json/Effect/StarDustShot.json");

	// InvalidEffectで生成分初期化する
	starHandles.assign(starPos.size(), InvalidEffect);
}

// 魔法を生成
void Stardust::Emit(MagicManager* manager, const MagicSpawnInfo& info, const StardustConfig& config)
{
	// 発射方向を計算する
	DirectX::XMFLOAT3 StarPos = CalcSpawnPosition(starPos[shotStarNum], info, config);

	// プレイヤーへの向き
	DirectX::XMVECTOR S = DirectX::XMLoadFloat3(&StarPos);
	DirectX::XMVECTOR T = DirectX::XMLoadFloat3(&info.targetPos);
	DirectX::XMVECTOR PVec = DirectX::XMVectorSubtract(T, S);
	DirectX::XMVECTOR PDir = DirectX::XMVector3Normalize(PVec);

	//  星座の中心位置を求める
	DirectX::XMFLOAT3 centerPos = CalcSpawnPosition({0, 0, 0}, info, config);

	// 星座の中心位置から星の位置へのベクトル
	DirectX::XMVECTOR SVec = DirectX::XMVectorSubtract(S, DirectX::XMLoadFloat3(&centerPos));
	DirectX::XMVECTOR SDir = DirectX::XMVector3Normalize(SVec);
	DirectX::XMVECTOR Dir = DirectX::XMVectorAdd(PDir, DirectX::XMVectorScale(SDir, config.spreadStrength));

	DirectX::XMFLOAT3 aimDir{};
	DirectX::XMStoreFloat3(&aimDir, DirectX::XMVector3Normalize(Dir));

	// 弾を生成
	MagicProjectile* magic = new MagicProjectile(manager, "StarDustShot");

	magic->SetOwner(info.owner); // 誰が撃ったか

	// 直進移動コンポーネントセット
	magic->SetMoveComponent(std::make_unique<HomingMove>(info.target, config.homing));

	magic->SetShape(HitBoxShape::Sphere);  // 当たり判定の形状

	magic->SetRadius(config.hitRadius);			// 当たり判定の半径
	magic->SetDamage(config.damage);			// 生身へのダメージ
	magic->SetGuardDamage(config.guardDamage);	// 防御魔法へのダメージ

	magic->SetSpeed(config.speed);				// 弾速
	magic->SetLifeTimer(config.lifeTimer);		// 射程(生存時間)
	magic->SetWaitTimer(0.0f);
	magic->SetIsAlive(true);
	//magic->SetHitEffect(rapidHitEfc, 1.0f);
	magic->SetUseBurstEffect(true);

	// 発射
	magic->Launch(aimDir, StarPos, 0.0f);
	info.owner->ConsumMagic(config.magicCost);

	// 次に発射のためにインデックスを１つ進める
	++shotStarNum;
}

// 更新処理
void Stardust::Update(float elapsedTime, MagicManager* manager, const MagicSpawnInfo& info, const StardustConfig& config, bool isTriggered)
{
	auto& effectManager = CustomEffectManager::Instance();


	if (!isTriggered)
	{
		for (int i = 0; i < starPos.size(); ++i)
		{
			// エフェクトを全部止める
			effectManager.Stop(starHandles[i]);

			// 最初に戻す
			starHandles[i] = InvalidEffect;
			createdStar = 0;
			shotStarNum = 0;
			shotTimer = 0.0f;
			stage = StarStage::Create;
		}
			return;
	}

	// エフェクトの位置を更新する
	DirectX::XMFLOAT3 startPos{};
	for (int i = 0; i < starPos.size(); ++i)
	{
		startPos = CalcSpawnPosition(starPos[i], info, config);
		effectManager.SetPosition(starHandles[i], startPos);
	}

	// タイマーを更新する
	shotTimer -= elapsedTime;
	if (shotTimer > 0.0f) return; // 時間が来た時だけ処理させる

	switch (stage)
	{
	case Stardust::StarStage::Create:
	{
		DirectX::XMFLOAT3 createPos = CalcSpawnPosition(starPos[createdStar], info, config);

		// 灯した番号のエフェクトを再生する
		starHandles[createdStar] = effectManager.PlayEffect("StarDustSpawn", createPos, { 0, 0, 0 }, { 1, 1, 1 });
		++createdStar; // 灯した数を更新する
		shotTimer = config.starSpawnInterval; // 時間を入れる

		// 星がそろったら発射準備完了にする
		if (starPos.size() == createdStar)
		{
			stage = StarStage::Shot;
			shotTimer = 0.5f; // 0.5fは完成した星を見せる時間
		}

		break;
	}
	case Stardust::StarStage::Shot:
		if (shotStarNum >= starPos.size()) break;

		// 生成
		effectManager.Stop(starHandles[shotStarNum]);
		starHandles[shotStarNum] = InvalidEffect;
		Emit(manager, info, config);
		shotTimer = config.interval;

		break;
	}
}

// GUI描画
void Stardust::DrawGUI(StardustConfig& config)
{
	if (ImGui::CollapsingHeader(u8"星屑"))
	{
		if (ImGui::Button(u8"保存##Stardust"))
		{
			config.Save();
		}
		ImGui::SameLine();
		if (ImGui::Button(u8"読み込み##Stardust"))
		{
			config.Load(); // JSONから読み込み
		}
		ImGui::Separator();

		ImGui::Text(u8"基本パラメーター");
		ImGui::DragFloat(u8"ダメージ", &config.damage, 0.1f);
		ImGui::DragFloat(u8"防御魔法へのダメージ", &config.guardDamage, 0.1f);
		ImGui::DragFloat(u8"MPコスト", &config.magicCost, 0.1f);
		ImGui::DragFloat(u8"弾速", &config.speed, 0.1f);
		ImGui::DragFloat(u8"寿命", &config.lifeTimer, 0.1f);
		ImGui::DragFloat(u8"当たり判定の半径", &config.hitRadius, 0.1f);
		ImGui::DragFloat3(u8"生成位置のオフセット", &config.spawnOffset.x, 0.01f);
		ImGui::DragFloat(u8"何秒ごとに撃つか", &config.interval, 0.01f);
		ImGui::DragFloat(u8"次を撃つまでの残り時間", &shotTimer, 0.01f);
		ImGui::Separator();

		ImGui::Text(u8"ホーミング設定");
		ImGui::DragFloat(u8"追尾する時間", &config.homing.homingDulation, 0.1f);
		ImGui::DragFloat(u8"追尾を止める距離", &config.homing.homingRadius, 0.1f);

		float turn = DirectX::XMConvertToDegrees(config.homing.turnSpeed);
		ImGui::DragFloat(u8"旋回速度", &turn, 0.1f);
		config.homing.turnSpeed = DirectX::XMConvertToRadians(turn);
		ImGui::Separator();

		ImGui::Text(u8"固有設定");
		ImGui::DragFloat(u8"星同士の間隔", &config.starSpace, 0.1f);
		ImGui::DragFloat(u8"星々の生成間隔", &config.starSpawnInterval, 0.1f);
		ImGui::DragFloat(u8"星々の拡散率", &config.spreadStrength, 0.1f);
	}
}

DirectX::XMFLOAT3 Stardust::CalcSpawnPosition(DirectX::XMFLOAT3 localPos, const MagicSpawnInfo& info, const StardustConfig& config) const
{
	// オフセットの合成
	DirectX::XMFLOAT3 totalOffset = {
		config.spawnOffset.x - localPos.x * config.starSpace,
		config.spawnOffset.y + localPos.y * config.starSpace,
		config.spawnOffset.z + localPos.z * config.starSpace,
	};

	// 6か所の発射位置のワールド座標を計算する
	// 水平方向の前方向
	float len = sqrtf(info.direction.x * info.direction.x + info.direction.z * info.direction.z);
	DirectX::XMFLOAT3 forward = { 0.0f, 0.0f, 0.0f };
	if (len > 0.0001f)
	{
		// 正規化する
		forward.x = info.direction.x / len;
		forward.z = info.direction.z / len;
	}

	// 前方向から右方向ベクトルを作る
	DirectX::XMFLOAT3 right = { forward.z, 0.0f, -forward.x };

	// プレイヤーの位置・向きからワールド座標を求める
	DirectX::XMFLOAT3 resultStartPos;
	resultStartPos.x = info.position.x + (right.x * totalOffset.x) + (forward.x * totalOffset.z);
	resultStartPos.y = info.position.y + totalOffset.y;
	resultStartPos.z = info.position.z + (right.z * totalOffset.x) + (forward.z * totalOffset.z);

	return resultStartPos;
}