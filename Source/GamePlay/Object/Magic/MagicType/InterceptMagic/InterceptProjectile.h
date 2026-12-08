#pragma once
#include "GamePlay/Object/Magic/MagicProjectile.h"


// ’e‚ð’Ç‚¢‚©‚¯‚é’e
class InterceptProjectile : public MagicProjectile
{
public:
	InterceptProjectile(MagicManager* manager, const std::string& effectPath = "")
		: MagicProjectile(manager, effectPath){ }

	// XVˆ—
	void Update(float elapsedTime) override;

	void SetTarget(MagicBase* target)
	{
		targetId = target->GetId();
		targetManager = target->GetManager();
	}
	void SetUseShake(bool flag) { useShake = flag; }

	void SetDrain(float d) { drain = d; }
private:
	int targetId = 0;
	MagicManager* targetManager = nullptr;
	bool useShake = false;
	float drain = 0.0f;
};