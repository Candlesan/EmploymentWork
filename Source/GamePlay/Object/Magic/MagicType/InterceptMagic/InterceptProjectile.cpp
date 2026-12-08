#include "InterceptProjectile.h"
#include "GamePlay/Object/Magic/MagicManager.h"
#include "GamePlay/Object/CameraShake/CameraShake.h"


// 更新処理
void InterceptProjectile::Update(float elapsedTime)
{
	if (!isAlive) return; // 生きていなかったら処理しない

	// 狙った弾がもう消えていたら、自分も消える
	MagicBase* target = targetManager->FindById(targetId);
	if (target == nullptr)
	{
		OnTerminate(); // エフェクトと弾を消す
		return;
	}

	DirectX::XMVECTOR targetPos = DirectX::XMLoadFloat3(&target->GetPosition());
	DirectX::XMVECTOR toTarget = DirectX::XMVectorSubtract(targetPos, DirectX::XMLoadFloat3(&position)); // 目標までの距離 = 標的の魔法 - 自分の魔法の位置
	float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(toTarget)); // 距離

	// 速い弾とすれ違わないように1フレームで動く分も足す
	float targetMove = DirectX::XMVectorGetX(DirectX::XMVector3Length(
		DirectX::XMVectorSubtract(targetPos, DirectX::XMLoadFloat3(&target->GetPrevPosition())))); // 1フレームで動いた相手の魔法 = 標的の魔法 - 前フレームの自分の魔法の位置
	float reach = radius + target->GetRadius() + GetSpeed() * elapsedTime + targetMove;

	// 届いたら両方消える
	if (distance <= reach)
	{
		if (target->TryIntercept(owner, drain) && useShake)
		{
			CameraShakeManager::Instance().Add(position, 23.0f, 0.8f, 0.1f);
		}

		OnTerminate();
		return;
	}

	// 相手の方を向いて進む
	DirectX::XMStoreFloat3(&direction, DirectX::XMVectorScale(toTarget, 1.0f / distance));
	MagicProjectile::Update(elapsedTime);
}
