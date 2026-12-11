#include "InterceptMagic.h"

// ゲーム
#include "GamePlay/Object/Character/Character.h"
#include "GamePlay/Object/Magic/MagicProjectile.h"
#include "GamePlay/Object/Magic/MagicType/InterceptMagic/InterceptProjectile.h"
#include "GamePlay/Object/Magic/MagicMove/StraightMagic/StraightMove.h"

// システム
#include "System/Effect/EffectManager.h" 
#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h" 

#include <imgui.h>

// 初期化
void InterceptMagic::Initialize()
{
	auto& effectManager = CustomEffectManager::Instance();

	// 迎撃魔法のエフェクトを初期化する
	effectManager.LoadEffectConfig("InterceptShot", "Data/Json/Effect/InterceptShot.json");
	effectManager.LoadEffectConfig("Intercept", "Data/Json/Effect/Intercept.json");
	effectManager.LoadEffectConfig("ManaOrb", "Data/Json/Effect/ManaOrb.json");
	effectManager.LoadEffectConfig("ManaDrain_foot", "Data/Json/Effect/ManaDrain_foot.json");
	effectManager.LoadEffectConfig("HealMP", "Data/Json/Effect/DrainHealHit.json");
	effectManager.GetOrCreateResident("Intercept");
}

void InterceptMagic::Emit(
	MagicManager* manager, const MagicSpawnInfo& info,
	const InterceptMagicConfig& config, MagicBase* target,
	float drain)
{
	DirectX::XMFLOAT3 localOffset = config.spawnOffsets[currentSpawnIndex];

	// オフセットの合成
	DirectX::XMFLOAT3 totalOffset = {
		config.spawnOffset.x + localOffset.x,
		config.spawnOffset.y + localOffset.y,
		config.spawnOffset.z + localOffset.z,
	};


	// ======================== 6か所の発射位置のワールド座標を計算する ===========================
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
	DirectX::XMFLOAT3 startPos = {
		info.position.x + (right.x * totalOffset.x) + (forward.x * totalOffset.z),
		info.position.y + totalOffset.y,
		info.position.z + (right.z * totalOffset.x) + (forward.z * totalOffset.z),
	};

	// ============================================================================================

	// ============================ 発射方向＋拡散の値を計算する ================================
	DirectX::XMVECTOR S = DirectX::XMLoadFloat3(&startPos);
	DirectX::XMVECTOR T = DirectX::XMLoadFloat3(&info.targetPos);
	DirectX::XMVECTOR V = DirectX::XMVectorSubtract(T, S);
	DirectX::XMVECTOR Dir = DirectX::XMVector3Normalize(V);

	DirectX::XMFLOAT3 dir;
	DirectX::XMStoreFloat3(&dir, Dir);

	// ==========================================================================================

	InterceptProjectile* magic = new InterceptProjectile(manager, interceptMagic);
	magic->SetOwner(info.owner);
	magic->SetMoveComponent(std::make_unique<StraightMove>());
	magic->SetHasCollision(false); // 体・ガード・壁に当たらない
	magic->SetRadius(config.hitRadius);
	magic->SetSpeed(config.speed);

	magic->SetTarget(target);
	magic->SetUseShake(config.useShake);
	target->SetInterceptReserved(true);
	magic->SetDrain(drain);

	magic->Launch(dir, startPos, 0.0f);
	info.owner->ConsumMagic(config.magicCost);

	currentSpawnIndex = (currentSpawnIndex + 1) % 6;
}

// 更新処理
bool InterceptMagic::Update(
	float elapsedTime,
	MagicManager* manager, const MagicSpawnInfo& info, const InterceptMagicConfig& config,
	bool isTriggered, MagicBase* target, float drain)
{
	// ボタンを押されているか
	if (!isTriggered) return false;

	// 時間を進める
	rapidTimer -= elapsedTime;

	if (rapidTimer > 0.0f) return false;
		
	// 弾を一定間隔で生成する
	Emit(manager, info, config, target, drain);
	rapidTimer = config.interval; // 内部でタイマーリセット

	return true;
}

void InterceptMagic::DrawGUI(InterceptMagicConfig& config)
{
	if (ImGui::Button(u8"保存##Intercept"))
	{
		config.Save();
	}
	ImGui::SameLine();
	if (ImGui::Button(u8"読み込み##Intercept"))
	{
		config.Load(); // JSONから読み込み
	}
	ImGui::Separator();

	ImGui::Text(u8"基本パラメーター");
	ImGui::DragFloat(u8"魔力消費量##Intercept", &config.magicCost, 0.01f);
	ImGui::DragFloat(u8"速度##Intercept", &config.speed, 0.01f);
	ImGui::DragFloat(u8"寿命##Intercept", &config.lifeTimer, 0.01f);
	ImGui::DragFloat(u8"射撃間隔##Intercept", &config.interval, 0.01f);
	ImGui::DragFloat(u8"当たり判定の半径##Intercept", &config.hitRadius, 0.01f);
	ImGui::Separator();

	ImGui::Text(u8"固有パラメータ");
	ImGui::DragFloat(u8"迎撃範囲", &config.interceptRadius, 0.01f);
	ImGui::DragFloat(u8"最大の吸収量", &config.maxDrain, 0.01f);
	ImGui::DragFloat(u8"最小の吸収量", &config.minDrain, 0.01f);
	ImGui::DragFloat(u8"1発撃つごとの減少量", &config.drainDecay, 0.01f);
	ImGui::DragFloat(u8"1秒当たりに戻る量", &config.drainRegene, 0.01f);
}