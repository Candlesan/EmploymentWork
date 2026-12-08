#include "DrainOrbManager.h"
#include "System/Core/Mathf.h"
#include "GamePlay/Object/Character/Character.h"


// 更新処理
void DrainOrbManager::Update(float elapsedTime)
{
	for (auto it = orbs.begin(); it != orbs.end();)
	{
		DrainOrb& orb = *it;

		if (!orb.receiver) return;

		// 経過時間
		orb.timer += elapsedTime;

		// 回復する人の胸当たりに向かって進む
		DirectX::XMFLOAT3 target;
		orb.receiver->GetBoneWorldPosition("spine_05", target);
		float dist = Mathf::Length(target, orb.posiiton);
		DirectX::XMFLOAT3 dir;
		Mathf::Direction(target, orb.posiiton, dir);

		// 時間が経つほど強く引き寄せる
		float accel = baseAccel + accelRate * orb.timer;
		orb.velocity.x += dir.x * accel * elapsedTime;
		orb.velocity.y += dir.y * accel * elapsedTime;
		orb.velocity.z += dir.z * accel * elapsedTime;

		// 外に逃げる力を段々弱くする
		orb.velocity.x *= (1.0f - dumping * elapsedTime);
		orb.velocity.y *= (1.0f - dumping * elapsedTime);
		orb.velocity.z *= (1.0f - dumping * elapsedTime);

		// 位置を更新する
		orb.posiiton.x += orb.velocity.x * elapsedTime;
		orb.posiiton.y += orb.velocity.y * elapsedTime;
		orb.posiiton.z += orb.velocity.z * elapsedTime;

		CustomEffectManager::Instance().SetPosition(orb.handle, orb.posiiton);

		// 届いたら回復して、エフェクトを消す
		if (dist < arriveRadius)
		{
			orb.receiver->RecoverMagic(orb.amount);
			CustomEffectManager::Instance().Stop(orb.handle);

			it = orbs.erase(it);
			continue;
		}

		++it;
	}
}

// オーブを出す
void DrainOrbManager::Spawn(const DirectX::XMFLOAT3& position, Character* receiver, float amount)
{
	if (amount <= 0.0f) return; // 吸収できる魔力が無かったら生成しない

	// 新しくオーブを作る
	DrainOrb newOrb{};
	newOrb.handle = CustomEffectManager::Instance().PlayEffect("ManaOrb", newOrb.posiiton, { 0, 0, 0 }, { 1, 1, 1 });

	newOrb.posiiton = position;
	newOrb.receiver = receiver;
	newOrb.amount = amount;
	newOrb.timer = 0.0f;

	// 初速を決める
	newOrb.velocity.x = Mathf::RandomRange(-1.0f, 1.0f) * orbSpeed;
	newOrb.velocity.y = Mathf::RandomRange(-1.0f, 1.0f) * orbSpeed;
	newOrb.velocity.z = Mathf::RandomRange(-1.0f, 1.0f) * orbSpeed;

	orbs.push_back(newOrb);
}

// シーン遷移とかゲーム終了時に消す
void DrainOrbManager::Clear()
{
	for (auto& orb : orbs)
	{
		CustomEffectManager::Instance().Stop(orb.handle);
		orb.receiver = nullptr;
	}

	orbs.clear();
}