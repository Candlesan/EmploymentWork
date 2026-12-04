#include "InterceptSkill.h"

#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h"

#include "GamePlay/Object/CameraShake/CameraShake.h"
#include "GamePlay/Object/Character/Character.h"

#include <imgui.h>


// ƒRƒ“ƒXƒgƒ‰ƒNƒ^
InterceptSkill::InterceptSkill()
{
	// ˜AŽË–‚–@‚ð‰Šú‰»
	interceptMagic.Initialize();
	config.Load(); // Json‚ð“Ç‚Ýž‚Ý

	config.useShake = true;
}

// ’·‰Ÿ‚µ
void InterceptSkill::OnHold(const MagicContext& ctx, float elapsedTime)
{
	if (!ctx.canCast) return;

	// Œ}Œ‚‚Ì’†SˆÊ’u
	DirectX::XMFLOAT3 centerPos = {
		ctx.base.position.x + centerOffset.x,
		ctx.base.position.y + centerOffset.y,
		ctx.base.position.z + centerOffset.z
	};

	// ˆê”Ô‹ß‚¢–‚–@‚ðŽæ“¾‚·‚é
	auto targets = ctx.opponentMagicManager->FindNearProjectiles(ctx.base.owner, centerPos, interceptRadius);

	MagicBase* targetMagic = nullptr;
	for (MagicBase* magic : targets)
	{
		// Œ}Œ‚o—ˆ‚é‚©‚Â•W“I‚ª‚¢‚é‚©‚Â‚±‚Á‚¿‚ÉŒü‚©‚Á‚Ä‚¢‚Ä‚¢‚éŽž
		if (magic->GetCanBeIntercepted() && !magic->GetInterceptReserved() && magic->IsApproaching(centerPos)) 
		{
			targetMagic = magic;
			break; // Å‰‚ÉŒ©‚Â‚©‚Á‚½‚Ì‚ð•Ô‚·
		}
	}
	if (targetMagic == nullptr) return; // Œ‚‚¿—Ž‚Æ‚¹‚é’e‚ª‚È‚¢

	// Œ}Œ‚‚·‚é•ûŒü‚ðŒvŽZ‚·‚é
	DirectX::XMVECTOR magicPos = DirectX::XMLoadFloat3(&targetMagic->GetPosition());
	DirectX::XMVECTOR playerPos = DirectX::XMLoadFloat3(&ctx.base.position);

	DirectX::XMFLOAT3 interceptDir{};
	DirectX::XMStoreFloat3(&interceptDir, DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(magicPos, playerPos)));

	// –‚–@‚ÌÝ’è
	MagicSpawnInfo spawnInfo = ctx.base;
	spawnInfo.direction = interceptDir;
	spawnInfo.targetPos = targetMagic->GetPosition();

	interceptMagic.Update(elapsedTime, ctx.magicManager, spawnInfo, config, true, targetMagic);
}

// GUI•`‰æ
void InterceptSkill::DrawGUI()
{
	if (ImGui::CollapsingHeader(u8"Œ}Œ‚"))
	{
		interceptMagic.DrawGUI(config);
	}
}

// ƒfƒoƒbƒNƒvƒŠƒ~ƒeƒBƒu•`‰æ
void InterceptSkill::RenderDebugPrimitive(const MagicContext& ctx, ShapeRenderer* renderer)
{
	if (!ctx.isCounterActive) return; // Œ}Œ‚’†‚¾‚¯•`‚­

	DirectX::XMFLOAT3 center = {
		ctx.base.position.x + centerOffset.x,
		ctx.base.position.y + centerOffset.y,
		ctx.base.position.z + centerOffset.z
	};

	// Œ}Œ‚”ÍˆÍ‚Ì‹…
	renderer->DrawSphere(center, interceptRadius, { 0.0f, 1.0f, 1.0f, 0.5f });
}
