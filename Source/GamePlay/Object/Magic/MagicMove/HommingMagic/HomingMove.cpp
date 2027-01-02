#include "HomingMove.h"
#include "GamePlay/Object/Character/Character.h"

#include <algorithm>

// コンストラクタ
HomingMove::HomingMove(const Character* target, const HomingMoveContext& context)
	:target(target), context(context)
{
}

// 更新処理
void HomingMove::UpdateMove(DirectX::XMFLOAT3& position, DirectX::XMFLOAT3& direction, float speed, float elapsedTime)
{
	// 追跡中
	if (isHoming)
	{
		// ターゲットがいなければ追従しない
		if (!target)
		{
			isHoming = false;
			return;
		}

		DirectX::XMFLOAT3 targetPos = target->GetPosition();
		targetPos.y += 1.2f; // 大体腰あたりの位置

		// ターゲットとの距離を計算
		float dx = targetPos.x - position.x;
		float dy = targetPos.y - position.y;
		float dz = targetPos.z - position.z;
		float dist = sqrtf(dx * dx + dy * dy + dz * dz);

		// 時間を進める
		homingTime += elapsedTime;

		if (dist < context.homingRadius					 // 追尾を止める範囲に入ったか
			|| homingTime >= context.homingDulation) // 追尾の時間を過ぎているか
		{
			isHoming = false;
		}

		float turnSpeed = context.turnSpeed * elapsedTime;

		//ターゲットまでのベクトルを算出
		DirectX::XMVECTOR Position = DirectX::XMLoadFloat3(&position);
		DirectX::XMVECTOR Target = DirectX::XMLoadFloat3(&targetPos);
		DirectX::XMVECTOR Vec = DirectX::XMVectorSubtract(Target, Position);

		//ゼロベクトルでないなら回転処理
		DirectX::XMVECTOR LengthSq = DirectX::XMVector3Length(Vec);
		float lengthSq;
		DirectX::XMStoreFloat(&lengthSq, LengthSq);
		if (lengthSq > 0.001f)
		{
			//ターゲットまでのベクトルを単位ベクトル化
			Vec = DirectX::XMVector3Normalize(Vec);

			//向いている方向ベクトルを算出
			DirectX::XMVECTOR Direction = DirectX::XMLoadFloat3(&direction);

			//前方方向ベクトルとターゲットまでのベクトルの内積(内積)を算出
			DirectX::XMVECTOR Dot = DirectX::XMVector3Dot(Direction, Vec);

			float dot;
			DirectX::XMStoreFloat(&dot, Dot);

			dot = std::clamp(dot, -1.0f, 1.0f);

			// 2つの単位ベクトルの角度が小さいほど
			// 内積から目標までの角度を出す
			float rot = acosf(dot); // 目標までの角度（ラジアン）
			if (rot > turnSpeed) rot = turnSpeed;

			//回転速度があるなら回転処理をする
			if (fabsf(rot) > 0.001f)
			{
				Direction = DirectX::XMLoadFloat3(&direction);

				//回転軸を算出
				DirectX::XMVECTOR Axis = DirectX::XMVector3Cross(Direction, Vec);
				Axis = DirectX::XMVector3Normalize(Axis);

				//回転軸と回転量から回転行列を算出
				DirectX::XMMATRIX Rotation = DirectX::XMMatrixRotationAxis(Axis, rot);

				Direction = DirectX::XMVector3TransformNormal(Direction, Rotation);

				Direction = DirectX::XMVector3Normalize(Direction);
				DirectX::XMStoreFloat3(&direction, Direction);
			}
		}
	}

	// 移動
	float moveDist = speed * elapsedTime;
	position.x += direction.x * moveDist;
	position.y += direction.y * moveDist;
	position.z += direction.z * moveDist;
}