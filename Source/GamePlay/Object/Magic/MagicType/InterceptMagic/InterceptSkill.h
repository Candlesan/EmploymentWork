#pragma once
#include "GamePlay/Object/Magic/IMagicSkill.h"
#include "GamePlay/Object/Magic/MagicType/InterceptMagic/InterceptMagic.h"
#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h"


class InterceptSkill : public IMagicSkill
{
public:
	InterceptSkill();

	void OnPress(const MagicContext& ctx) override;
	void OnHold(const MagicContext& ctx, float elapsedTime) override;
	void OnRelease(const MagicContext& ctx) override;

	void Update(const MagicContext& ctx, float elapsedTime) override;
	void DrawGUI() override;
	void RenderDebugPrimitive(const MagicContext& ctx, ShapeRenderer* renderer) override;

	const char* GetName() const override { return u8"迎撃魔法"; }
private:
	InterceptMagic interceptMagic; // 技専用のインスタンス
	InterceptMagic::InterceptMagicConfig config; // 技専用の設定

	float interceptRadius = 50.0f; // 迎撃範囲
	DirectX::XMFLOAT3 centerOffset = { 0.0f, 1.0f, 0.0f }; // 中心位置

	bool isHolding = false; // 押し続けているか
	float currentDrain = 0.0f; // 現在の吸収量

	EffectHandle ManaDrain_foot = InvalidEffect;   // 追従エフェクトのハンドル
};