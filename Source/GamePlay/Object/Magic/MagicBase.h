#pragma once
#include "System/Renderer/ShapeRenderer/ShapeRenderer.h"
#include "System/Graphic/RenderContext.h"

#include "GamePlay/Object/Collision/Collision.h"

#include <memory>
#include <string>

// 前方宣言
class MagicManager;
class Character;


// 通常魔法の状態
enum class NormalMagicLevel { Normal, Charged };

// 迎撃用の構造体
struct InterceptProfile
{
	NormalMagicLevel normalLevel = NormalMagicLevel::Normal; // 連射魔法の時は当たらない
	float magicRefund = 0.0f; // 迎撃成功時の返ってくる魔力量
};

// 当たり判定
enum class HitTarget { Character, Guard, Arena };
struct HitInfo
{
	HitTarget target;
	Character* character = nullptr; // 壁ならnullptr
	DirectX::XMFLOAT3 pos;
};


class MagicBase
{
public:
	MagicBase(MagicManager* manager);
	virtual~MagicBase(){}
	
	virtual void Update(float elapsedTime) = 0;
	virtual void Render(const RenderContext& rc) = 0;

	// デバッグプリミティブ描画 
	virtual void RenderDebugPrimitive(ShapeRenderer* renderer) = 0;

	// 破棄
	void Destroy();

	//消滅するときのリセット処理
	virtual void OnTerminate() = 0;

	// 位置取得 
	const DirectX::XMFLOAT3& GetPosition() const { return position; }

	// 方向取得 
	const DirectX::XMFLOAT3& GetDirection() const { return direction; }

	// 半径取得
	float GetRadius() const { return radius; }
	void SetRadius(float r) { radius = r; }

	// 高さ
	float GetHeight() const { return height; }
	void SetHeight(float h) { height = h; }

	// ダメージ取得
	virtual float GetDamage() const { return damage; }
	void SetDamage(float d) { damage = d; }

	// 形状のゲッター/セッター
	void SetShape(HitBoxShape s) { shape = s; }
	HitBoxShape GetShape() const { return shape; }
	void SetHasCollision(bool flag) { hasCollison = flag; }

	// 当たった時の処理
	virtual void OnHit(const HitInfo& info);

	// 通常魔法の状態
	NormalMagicLevel GetNormalMagicLevel() const { return interceptProfile.normalLevel; }
	void SetNormalMagicLevel(NormalMagicLevel level) { interceptProfile.normalLevel = level; }

	// 迎撃成功時の魔力回復のゲッター
	float GetMagicmagicRefund() const { return interceptProfile.magicRefund; }
	void SetMagicmagicRefund(float regein) { interceptProfile.magicRefund = regein; }
	virtual bool TryIntercept(Character* interceptor, float drain); // 撃ち落とせるなら
	void SetCanBeIntercepted(bool flag) { canBeIntercepted = flag; }
	bool GetCanBeIntercepted() { return canBeIntercepted; }

	// 魔法を撃った人
	Character* GetOwner() const { return owner; }
	void SetOwner(Character* o) { owner = o; }

	// 現在生きているか
	bool GetIsAlive() const { return isAlive; }
	void SetIsAlive(bool flag) { isAlive = flag; }

	// 防御魔法へのダメージ
	float GetGuardDamage() const { return guardDamage; }
	void SetGuardDamage(float d) { guardDamage = d; }

	// ヒットエフェクトを出す関数
	void PlayHitEffect(const DirectX::XMFLOAT3& pos);
	void SetHitEffect(const std::string& name, float scale = 1.0f)
	{
		hitEffectName = name;
		hitEffectScale = scale;
	}
	void SetUseBurstEffect(bool flag) { useBurstEffect = flag; }
	const DirectX::XMFLOAT3& GetPrevPosition() const { return prevPosition; }

	// カメラシェイクを渡す関数
	void SetHitShake(float strength, float duration, float radius);

	// コリジョンのセッター/ゲッター
	void SetHitArena(bool flag) { hitArena = flag; }
	bool GetHitArena() const { return hitArena; }
	bool GetHasCollision() const { return hasCollison; }

	int GetId() const { return id; } // 迎撃用のid
	MagicManager* GetManager() const { return manager; }
	void SetInterceptReserved(bool flag) { IsInterceptReserved = flag; }
	bool GetInterceptReserved() const { return IsInterceptReserved; }

	bool IsApproaching(const DirectX::XMFLOAT3& pos) const;
protected:
	// 行列更新処理 
	void UpdateTransform();

protected:
	// 基本パラメータ
	DirectX::XMFLOAT3 position = { 0, 0, 0 };
	DirectX::XMFLOAT3 direction = { 0, 0, 1 };
	DirectX::XMFLOAT3 scale = { 1, 1, 1 };
	DirectX::XMFLOAT4X4 transform = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	float radius = 1.0f;
	float height = 1.0f;
	float damage = 1.0f;
	float guardDamage = 0.0f;
	bool isAlive = true;

	// 親クラス
	MagicManager* manager = nullptr;

	HitBoxShape shape = HitBoxShape::Sphere;
	InterceptProfile interceptProfile;
	Character* owner = nullptr;

	// エフェクト
	std::string hitEffectName = "";
	float hitEffectScale = 1.0f;
	bool hitEffectPlayed = false;

	DirectX::XMFLOAT3 prevPosition = {};

	// カメラシェイク
	float hitShakeStrength = 0.0f; // 0なら揺らさない
	float hitShakeDuration = 0.0f;
	float hitShakeRadius = 0.0f;   // 0以下なら位置なしの揺れ

	int  id						= 0;	 //  弾ごとの番号
	bool canBeIntercepted		= false; // 撃ち落とせるか
	bool IsInterceptReserved	= false; // 迎撃で狙われているか
	bool hasCollison			= true;  // 当たり判定を集める
	bool hitArena				= true;  // 壁・ステージに当たるか
	bool useBurstEffect			= false; // 単発エフェクトを出すか
};