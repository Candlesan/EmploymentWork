#include "RapidMagic.h"

// ゲーム
#include "GamePlay/Object/Character/Character.h"
#include "GamePlay/Object/Magic/MagicProjectile.h"
#include "GamePlay/Object/Magic/MagicMove/StraightMagic/StraightMove.h"

// システム
#include "System/Effect/EffectManager.h" 

#include <imgui.h>


// 初期化
void RapidMagic::Initialize()
{
	auto& effectManager = CustomEffectManager::Instance();

	// 連射魔法
	effectManager.LoadEffectConfig("RapidMagic", "Data/Json/Effect/RapidFireMagic2.json");
	effectManager.LoadEffectConfig("RapidHit", "Data/Json/Effect/RapidHit2.json");
	effectManager.LoadEffectConfig("MagicCircle", "Data/Json/Effect/MagicCircle_Fast.json");
	effectManager.GetOrCreateResident("RapidHit");
	effectManager.Prewarm("MagivVircle", 8); // 最初の8発だけ読み込んでおく
}

// 魔法を生成
void RapidMagic::Emit(MagicManager* manager, const MagicSpawnInfo& info, const RapidMagicConfig& config)
{
	// ============================ 発射方向＋拡散の値を計算する ================================
	DirectX::XMFLOAT3 startPos = CalcSpawnPosition(currentSpawnIndex, info, config);
	DirectX::XMVECTOR S = DirectX::XMLoadFloat3(&startPos);
	DirectX::XMVECTOR T = DirectX::XMLoadFloat3(&info.targetPos);
	DirectX::XMVECTOR V = DirectX::XMVectorSubtract(T, S);
	DirectX::XMVECTOR Dir = DirectX::XMVector3Normalize(V);

	DirectX::XMStoreFloat3(&aimDir, Dir);

	// 拡散を入れる
	std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
	float a = dist01(rng); //0.0f～1.0fのランダムな値

	float r = config.diffusion * sqrtf(dist01(rng)); // 中心からの距離
	float theta = dist01(rng) * DirectX::XM_2PI; // 角度

	float offsetX = r * cosf(theta);
	float offsetY = r * sinf(theta);

	aimDir.x += offsetX;
	aimDir.y += offsetY;

	// ==========================================================================================

	// 弾を生成
	MagicProjectile* magic = new MagicProjectile(manager, rapidMagic);

	magic->SetOwner(info.owner); // 誰が撃ったか

	// 直進移動コンポーネントセット
	magic->SetMoveComponent(std::make_unique<StraightMove>());

	magic->SetShape(HitBoxShape::Sphere);  // 当たり判定の形状

	magic->SetRadius(config.hitRadius);			// 当たり判定の半径
	magic->SetDamage(config.damage);			// 生身へのダメージ
	magic->SetGuardDamage(config.gaurdDamage);	// 防御魔法へのダメージ

	if (info.owner != nullptr)
	{
		magic->SetCanBeIntercepted(true);
		magic->SetMagicmagicRefund(config.magicCost + config.interceptBonus);
	}

	magic->SetSpeed(config.speed);				// 弾速
	magic->SetLifeTimer(config.lifeTimer);		// 射程(生存時間)
	magic->SetWaitTimer(0.0f);
	magic->SetIsAlive(true);
	magic->SetHitEffect(rapidHitEfc, 1.0f);
	magic->SetUseBurstEffect(true);

	// 発射
	magic->Launch(aimDir, startPos, 0.0f);
	info.owner->ConsumMagic(config.magicCost);

	// 次に発射のためにインデックスを１つ進める
	currentSpawnIndex = (currentSpawnIndex + 1) % 6;
}

// 更新処理
void  RapidMagic::Update(float elapsedTime, MagicManager* manager, const MagicSpawnInfo& info, const RapidMagicConfig& config, bool isTriggered)
{
	CustomEffectManager& effectManager = CustomEffectManager::Instance();

	//　スポーン位置に魔法陣を出す
	DirectX::XMFLOAT3 startPos = CalcSpawnPosition(currentSpawnIndex, info, config);

	if (isTriggered)
	{
		rapidTimer -= elapsedTime;

		if (rapidTimer <= 0.0f)
		{
			circles.push_back({ CustomEffectManager::Instance().PlayEffect("MagicCircle", startPos, circleAngle, { 1, 1, 1 }) , currentSpawnIndex });

			// 生成
			Emit(manager, info, config);
			rapidTimer = config.rapidInterval; // 内部でタイマーリセット
		}
	}

	for (auto& it = circles.begin(); it != circles.end();)
	{
		if (!effectManager.Exists(it->handle))
		{
			it = circles.erase(it); // 生きてないものは消す
			continue;
		}

		effectManager.SetPosition(it->handle, CalcSpawnPosition(it->slot, info, config));
		effectManager.SetAngle(it->handle, CalcSpawnAngle(it->slot, info, config));
		++it;
	}
}

// GUI描画
void RapidMagic::DrawGUI(RapidMagicConfig& config)
{
	if (ImGui::Button(u8"保存##Rapid"))
	{
		config.Save();
	}
	ImGui::SameLine();
	if (ImGui::Button(u8"読み込み##Rapid"))
	{
		config.Load(); // JSONから読み込み
	}
	ImGui::Separator();

	ImGui::DragFloat(u8"発射間隔##Rapid", &config.rapidInterval, 0.01f);
	ImGui::DragFloat(u8"拡散##Rapid", &config.diffusion, 0.1f);
	ImGui::DragFloat(u8"生身へのダメージ##Rapid", &config.damage, 0.1f);
	ImGui::DragFloat(u8"防御魔法へのダメージ##Rapid", &config.gaurdDamage, 0.1f);
	ImGui::DragFloat(u8"魔法の速度##Rapid", &config.speed, 0.1f);
	ImGui::DragFloat(u8"魔力消費量##Rapid", &config.magicCost, 0.1f);
	ImGui::DragFloat(u8"迎撃時の還元ボーナス##Rapid", &config.interceptBonus, 0.1f);


	ImGui::DragFloat3(u8"手元オフセット##rapid", &config.spawnOffset.x, 0.1f);
	ImGui::Separator();

	if (ImGui::TreeNode(u8"スポーン位置調整 (6箇所)"))
	{
		for (int i = 0; i < 6; ++i)
		{
			std::string label = u8"ポイント " + std::to_string(i + 1);
			ImGui::DragFloat3(label.c_str(), &config.spawnOffsets[i].x, 0.05f);
		}
		ImGui::TreePop();
	}
}

// スポーン位置を計算する関数
DirectX::XMFLOAT3 RapidMagic::CalcSpawnPosition(int index, const MagicSpawnInfo& info, const RapidMagicConfig& config) const
{
	DirectX::XMFLOAT3 localOffset = config.spawnOffsets[index];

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
	DirectX::XMFLOAT3 resultStartPos;
	resultStartPos.x = info.position.x + (right.x * totalOffset.x) + (forward.x * totalOffset.z);
	resultStartPos.y = info.position.y + totalOffset.y;
	resultStartPos.z = info.position.z + (right.z * totalOffset.x) + (forward.z * totalOffset.z);

	// ============================================================================================

	return resultStartPos;
}

// スポーンの向きを計算する関数
DirectX::XMFLOAT3 RapidMagic::CalcSpawnAngle(int index, const MagicSpawnInfo& info, const RapidMagicConfig& config)
{
	// 魔法陣の向き
	DirectX::XMFLOAT3 resultAngle{};
	float yaw = atan2f(info.direction.x, info.direction.z);
	float horizontal = sqrtf(info.direction.x * info.direction.x + info.direction.z * info.direction.z);
	float pitch = atan2f(-info.direction.y, horizontal);
	resultAngle.x += DirectX::XMConvertToDegrees(pitch);
	resultAngle.y += DirectX::XMConvertToDegrees(yaw);

	return resultAngle;
}
