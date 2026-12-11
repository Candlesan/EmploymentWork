#include "InterceptSkill.h"

#include "GamePlay/Object/CameraShake/CameraShake.h"
#include "GamePlay/Object/Character/Character.h"

#include <imgui.h>


// コンストラクタ
InterceptSkill::InterceptSkill()
{
	// 連射魔法を初期化
	interceptMagic.Initialize();
	config.Load(); // Jsonを読み込み

	config.useShake = true;
	currentDrain = config.maxDrain;
}

// 押した瞬間
void InterceptSkill::OnPress(const MagicContext& ctx)
{
	isHolding = true;
}

// 長押し
void InterceptSkill::OnHold(const MagicContext& ctx, float elapsedTime)
{
	if (!ctx.canCast) return;

	// 迎撃の中心位置
	DirectX::XMFLOAT3 centerPos = {
		ctx.base.position.x + centerOffset.x,
		ctx.base.position.y + centerOffset.y,
		ctx.base.position.z + centerOffset.z
	};

	// 一番近い魔法を取得する
	auto targets = ctx.opponentMagicManager->FindNearProjectiles(ctx.base.owner, centerPos, interceptRadius);

	MagicBase* targetMagic = nullptr;
	for (MagicBase* magic : targets)
	{
		// 迎撃出来るかつ標的がいるかつこっちに向かっていている時
		if (magic->GetCanBeIntercepted() && !magic->GetInterceptReserved() && magic->IsApproaching(centerPos)) 
		{
			targetMagic = magic;
			break; // 最初に見つかったのを返す
		}
	}
	if (targetMagic == nullptr) return; // 撃ち落とせる弾がない

	// 迎撃する方向を計算する
	DirectX::XMVECTOR magicPos = DirectX::XMLoadFloat3(&targetMagic->GetPosition());
	DirectX::XMVECTOR playerPos = DirectX::XMLoadFloat3(&ctx.base.position);

	DirectX::XMFLOAT3 interceptDir{};
	DirectX::XMStoreFloat3(&interceptDir, DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(magicPos, playerPos)));

	// 魔法の設定
	MagicSpawnInfo spawnInfo = ctx.base;
	spawnInfo.direction = interceptDir;
	spawnInfo.targetPos = targetMagic->GetPosition();

	// 撃ったら吸収量を減らす
	if (interceptMagic.Update(elapsedTime, ctx.magicManager, spawnInfo, config, true, targetMagic, currentDrain))
	{
		currentDrain -= targetMagic->GetDamage() * config.drainDecay;
		currentDrain = (std::max)(currentDrain, config.minDrain);
	}
}

// 離したとき
void InterceptSkill::OnRelease(const MagicContext& ctx)
{
	isHolding = false;
}

// 更新処理
void InterceptSkill::Update(const MagicContext& ctx, float elapsedTime)
{
	CustomEffectManager& manager = CustomEffectManager::Instance();
	DirectX::XMFLOAT3 followPos;
	ctx.base.owner->GetBoneWorldPosition("root", followPos);

	if (isHolding)
	{
		// まだ生きているかを確認する
		if (!manager.Exists(ManaDrain_foot))
		{
			ManaDrain_foot = manager.PlayEffect("ManaDrain_foot", followPos, { 0, 0, 0 }, { 1, 1, 1 });
		}
		else
		{
			// 出してる間はプレイヤーに追従させる
			manager.SetPosition(ManaDrain_foot, followPos);
		}
	}
	else
	{
		//manager.Stop(ManaDrain);
		manager.Stop(ManaDrain_foot);

		// 離している間だけドレイン量を戻す
		currentDrain = (std::min)(currentDrain + config.drainRegene * elapsedTime, config.maxDrain);
	}
}

// GUI描画
void InterceptSkill::DrawGUI()
{
	if (ImGui::CollapsingHeader(u8"迎撃"))
	{
		interceptMagic.DrawGUI(config);
		ImGui::DragFloat(u8"現在の吸収量", &currentDrain, 0.01f);
	}
}

// デバックプリミティブ描画
void InterceptSkill::RenderDebugPrimitive(const MagicContext& ctx, ShapeRenderer* renderer)
{
	if (!ctx.isCounterActive) return; // 迎撃中だけ描く

	DirectX::XMFLOAT3 center = {
		ctx.base.position.x + centerOffset.x,
		ctx.base.position.y + centerOffset.y,
		ctx.base.position.z + centerOffset.z
	};

	// 迎撃範囲の球
	renderer->DrawSphere(center, interceptRadius, { 0.0f, 1.0f, 1.0f, 0.5f });
}