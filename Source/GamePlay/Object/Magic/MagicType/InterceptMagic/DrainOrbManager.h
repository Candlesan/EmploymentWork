#pragma once
#include "system/UI/EffectEditor/EffectManager/CustomEffectManager.h"
#include <DirectXMath.h>
#include <vector>

class Character;

// ドレインするオーブを動かすクラス
class DrainOrbManager
{
public:
	struct DrainOrb
	{
		EffectHandle handle;
		DirectX::XMFLOAT3 posiiton;
		DirectX::XMFLOAT3 velocity;
		Character* receiver;	// 回復する人
		float amount;			// 回復量
		float timer;			// 経過時間
	};

public:
	static DrainOrbManager& Instance()
	{
		static DrainOrbManager instance;
		return instance;
	}

	// 更新処理
	void Update(float elapsedTime);

	// オーブを生成
	void Spawn(const DirectX::XMFLOAT3& position, Character* receiver, float amount);

	// オーブを消す
	void Clear();

private:
	DrainOrbManager() = default;
	~DrainOrbManager() = default;

private:
	std::vector<DrainOrb> orbs;
	float orbSpeed = 10.0f;		// 速度
	float baseAccel = 30.0f;	// 元の加速度
	float accelRate = 120.0f;	// 加速度
	float dumping = 3.0f;		// 減衰力
	float arriveRadius = 1.0f;	// 取得範囲

	EffectHandle HealMP = InvalidEffect;
	DirectX::XMFLOAT3 HealMPPos = { 0, 0, 0 };
	Character* healReceiver = nullptr; // 回復エフェクトの追従先
};