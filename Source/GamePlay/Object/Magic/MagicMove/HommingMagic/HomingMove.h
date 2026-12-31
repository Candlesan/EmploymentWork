#pragma once
#include "GamePlay/Object/Magic/IMagicMove.h"
#include <memory>

class Character;

class HomingMove : public IMagicMove
{
public:
	struct HomingMoveContext
	{
		float turnSpeed = DirectX::XMConvertToRadians(60); // ‰ñ“]‘¬“x
		float homingRadius = 1.0f;	 // ’Ç”ö‚ð‚â‚ß‚é‹——£
		float homingDulation = 5.0f; // ’Ç”ö‚·‚éŽžŠÔ
	};

public:
	HomingMove(const Character* target, const HomingMoveContext& context);

	void UpdateMove(
		DirectX::XMFLOAT3& position,
		DirectX::XMFLOAT3& direction,
		float speed,
		float elapsedTime)override;

private:
	HomingMoveContext context;
	const Character* target;
	float homingTime = 0.0f;
	bool isHoming = true;
};