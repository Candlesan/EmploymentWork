#include "MagicBase.h"

// システム
#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h"

// ゲーム
#include "GamePlay/Object/Character/Character.h"
#include "GamePlay/Object/Magic/MagicManager.h"
#include "GamePlay/Object/CameraShake/CameraShake.h"
#include "GamePlay/Object/Magic/MagicType/InterceptMagic/DrainOrbManager.h"

#include <algorithm>


// コンストラクタ
MagicBase::MagicBase(MagicManager* manager)
	: manager(manager)
{
	// 生成時にマネージャーに登録する
	manager->Register(this);

	static int nextId = 0;
	id = ++nextId;
}

// 破棄
void MagicBase::Destroy()
{
	// マネージャーから自分自身を削除する
	manager->Remove(this);
}

// ヒットエフェクトを出す関数
void MagicBase::PlayHitEffect(const DirectX::XMFLOAT3& pos)
{
	if (hitEffectPlayed) return; 
	hitEffectPlayed = true;

	// カメラシェイク
	CameraShakeManager::Instance().Add(pos, hitShakeRadius, hitShakeStrength, hitShakeDuration);

	if (hitEffectName.empty()) return; // エフェクトが設定

	// 進んでいた向きをエフェクトの角度にする
	float yaw = atan2f(direction.x, direction.z);
	float pitch = -asinf(std::clamp(direction.y, -1.0f, 1.0f));

	DirectX::XMFLOAT3 angle = {
		DirectX::XMConvertToDegrees(pitch),
		DirectX::XMConvertToDegrees(yaw),
		0.0f
	};

	DirectX::XMFLOAT3 scale = { hitEffectScale, hitEffectScale, hitEffectScale };

	if (useBurstEffect)
	{
		// 単発で出す
		CustomEffectManager::Instance().PlayBurst(hitEffectName, pos, angle, scale);
	}
	else
	{
		// 普通に再生する
		CustomEffectManager::Instance().PlayEffect(hitEffectName, pos, angle, scale);
	}
}

// 当たった時の処理
void MagicBase::OnHit(const HitInfo& info)
{
	if (!isAlive) return; // 生きているか確認

	switch (info.target)
	{
	case HitTarget::Character:
		// キャラクターならダメージを与える出す
		info.character->ApplyDamage(GetDamage());
		PlayHitEffect(info.pos);
		OnTerminate();

		break;
	case HitTarget::Guard:
		// ガードならガードの耐久値にダメージを与えエフェクトを出す
		info.character->OnGuardHit(guardDamage);
		PlayHitEffect(info.pos);
		OnTerminate();

		break;
	case HitTarget::Arena:
		// ステージならエフェクトを出す
		PlayHitEffect(info.pos);
		OnTerminate();

		break;
	}
}

// 撃ち落とせるなら
bool MagicBase::TryIntercept(Character* interceptor, float drain)
{
	if (!isAlive || !canBeIntercepted) return false;

	// 撃ち落とした後の処理
	CustomEffectManager::Instance().PlayBurst("Intercept", position, { 0, 0, 0 }, { 1, 1, 1 });

	DrainOrbManager::Instance().Spawn(position, interceptor, drain);

	// ドレイン量がが攻撃力以上なら撃つ落とす
	if (drain >= damage)
	{
		OnTerminate();
		return true;
	}

	float ratio = (damage - drain) / damage; // ドレイン量ダメージを引く
	damage *= ratio;
	guardDamage *= ratio;

	return true;
}

// カメラシェイクを渡す関数
void MagicBase::SetHitShake(float strength, float duration, float radius)
{
	hitShakeStrength = strength;
	hitShakeDuration = duration;
	hitShakeRadius = radius;
}

bool MagicBase::IsApproaching(const DirectX::XMFLOAT3& pos) const
{
	// 弾の進む向きに pos があれば、向かってきている
	float dot = (pos.x - position.x) * direction.x
		+ (pos.y - position.y) * direction.y
		+ (pos.z - position.z) * direction.z;
	return dot > 0.0f;
}

// 行列更新
void MagicBase::UpdateTransform()
{
	DirectX::XMVECTOR Front, Up, Right;

	//前ベクトルを算出
	Front = DirectX::XMLoadFloat3(&direction);
	Front = DirectX::XMVector3Normalize(Front);

	//仮の上ベクトルを算出
	Up = DirectX::XMVectorSet(0.001f, 1, 0, 0);
	Up = DirectX::XMVector3Normalize(Up);

	//右ベクトルを算出
	Right = DirectX::XMVector3Cross(Up, Front);
	Right = DirectX::XMVector3Normalize(Right);

	//上ベクトルを算出
	Up = DirectX::XMVector3Cross(Right, Front);

	//計算結果を取り出し
	DirectX::XMFLOAT3 right, up, front;
	DirectX::XMStoreFloat3(&right, Right);
	DirectX::XMStoreFloat3(&up, Up);
	DirectX::XMStoreFloat3(&front, Front);

	//とりあえず、仮で回転を無視した行列を作成する
	transform._11 = right.x * scale.x;
	transform._12 = right.y * scale.y;
	transform._13 = right.z * scale.z;
	transform._14 = 0.0f;

	transform._21 = up.x * scale.x;
	transform._22 = up.y * scale.y;
	transform._23 = up.z * scale.z;
	transform._24 = 0.0f;

	transform._31 = front.x * scale.x;
	transform._32 = front.y * scale.y;
	transform._33 = front.z * scale.z;
	transform._34 = 0.0f;

	transform._41 = position.x;
	transform._42 = position.y;
	transform._43 = position.z;
	transform._44 = 1.0f;

	//発射方向
	this->direction = front;
}