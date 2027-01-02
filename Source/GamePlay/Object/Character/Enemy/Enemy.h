#pragma once

// システム
#include "System/Renderer/ModelRenderer/ModelRenderer.h"
#include "System/UI/AnimationSequence/AnimationSequence.h"
#include "System/UI/AnimationSequence/AnimationSequencerEditor.h"
#include "System/UI/BehaviorTreeEditor/BehaviorTreeEditor.h"
#include "System/Audio/AudioSource.h"
#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h"

// ゲームオブジェクト
#include "GamePlay/Object/Character/Animation/AnimationCharacter.h"

// ビヘイビアツリー
#include "GamePlay/Object/Character/Enemy/BehaviorTree/BehaviorTreeRunner.h"

// 魔法
#include "GamePlay/Object/Magic/MagicManager.h"
#include "GamePlay/Object/Magic/MagicType/NormalMagic/NormalMagic.h"
#include "GamePlay/Object/Magic/MagicType/RapidMagic/RapidMagic.h"
#include "GamePlay/Object/Magic/MagicType/Stardust/Stardust.h"

#include <memory>
#include <unordered_map>


class Enemy : public AnimationCharacter
{
public:
	// =========================================================================
	//  コンストラクタ・デストラクタ
	// =========================================================================
	Enemy() {};
	~Enemy();

	// =========================================================================
	//  ライフサイクル（ゲームの根幹の流れ）
	// =========================================================================
	void Initialize();
	void Update(float elapsedTime);
	void Render(RenderContext& rc, ModelRenderer* renderer);
	void DrawGUI();
	void RenderDebugPrimitive(ShapeRenderer* renderer);

	// =========================================================================
	//  外部アクション・AI制御
	// =========================================================================
	float GetCurrentMagic() const { return status.currentMagic; } // 現在の魔力量を返す

	// プレイヤーとの距離を取得
	float GetDistanceToPlayer() const;

	// ターゲットの座標に向かって旋回する
	void LockAtTarget(float elapsedTime, const DirectX::XMFLOAT3& targetPos);

	// ターゲットの方向を取得する(正規化済み)
	DirectX::XMFLOAT3 GetMoveDirection(const DirectX::XMFLOAT3& movePos) const;

	// =========================================================================
	//  セッター
	// =========================================================================
	// ── 基本パラメータ ──
	void SetMoveSpeed(float s) { moveSpeed = s; }

	// ── ステータス ──
	void SetHealth(float h) { status.currentHp = h; }
	void SetMaxHealth(float h) { status.maxHp = h; }

	// ── タイマー・AI制御 ──
	void SetRunTimer(float timer) { runTimer = timer; }
	void SetAttackCoolTimer(float timer) { attackCoolTimer = timer; }
	void SetAvoidCoolDownTimer(float timer) { avoidCoolDownTimer = timer; }
	void SetRandomValue(float value) { randomValue = value; }

	// ── 演出 ──
	void SetDissolveDelay(float delay) { dissolveDelay = delay; }
	void StartDissolve() { isDissolveStart = true; }
	void SetRimlight(DirectX::XMFLOAT4& light) { rimLight = light; }

	// =========================================================================
	//  ゲッター
	// =========================================================================
	// ── 基本パラメータ ──
	float GetMoveSpeed() const { return flightController.IsFlying() ? flightSpeed : moveSpeed; }
	float GetTurnSpeed() const { return turnSpeed; }

	// ── ステータス ──
	float GetHealth() { return status.currentHp; }
	float GetMaxHealth() { return status.maxHp; }

	// ── タイマー・戦闘 ──
	float GetRunTimer() const { return runTimer; } // 実行時間
	float GetAttackCoolTimer() const { return attackCoolTimer; } // 攻撃のクールダウン
	float GetIntercepRudius() const { return interceptRadius; } // 迎撃範囲の半径
	float GetAvoidCoolDownTimer() const{ return avoidCoolDownTimer; }
	float GetRandomValue() const { return randomValue; }

	// ── シーケンサー・マネージャー ──
	AnimationSequencer& GetAnimSequence() { return animSequence; }
	MagicManager& GetMagicManager() { return magicManager; }
	DefenseMagic& GetDefenseMagic() { return defenseMagic; }

	// ── 演出 ──
	bool IsDissolveFinished() const { return dissolve >= 1.0f; } // 死亡演出で消えきったか
	void SetDissolveSpeedMultiplier(float speed) { dissolveSpeedMultiplier = speed; }
	bool ChangeStage2(float elapsedTime); // 第2形態の変身処理

	// ── その他 ──
	float GetCollisionOffset() const { return collisionOffset; }

protected:
	// =========================================================================
	//  親子関係のオーバーライド（AnimationCharacterからの継承関数）
	// =========================================================================
	std::shared_ptr<Model> GetModel() override { return enemy; }
	const std::shared_ptr<Model> GetModel() const override { return enemy; }

	void OnStateChanged(const std::string& oldState, const std::string& newState);

	void OnDead() override;

	bool ApplyDamage(float damage) override;
private:
	// =========================================================================
	//  内部ヘルパー関数
	// =========================================================================

	// ── サウンド ──
	void UpdateSounds(const std::string& state);
	AudioSource* GetOrLoadSound(const std::string& soundName);

	// ── ビヘイビアツリー ──
	void ClearActiveNode() { moveBT.Abort(); attackBT.Abort(); defenseBT.Abort(); }
	bool IsFullBodyAction();
	bool UpdateForcedState(float elapsedTime);

	// ── 特殊ダメージ ──
	void CalcAcclimateDamge(float elapsedTime);

	// ── デバッグ ──
	void ShowDebugSwitch();
	void debugShot(float elapsedTime);

private:
	// =========================================================================
	//  メンバ変数（ジャンルごとにグループ化）
	// =========================================================================
	// ── 3Dモデル ──
	std::shared_ptr<Model> enemy;

	// ── 基本パラメータ（移動・回転） ──
	float moveSpeed = 5.0f;
	float flightSpeed = 20.0f;
	float turnSpeed = DirectX::XMConvertToRadians(720);

	// ── アニメーション関係 ──
	std::vector<Model::NodePose> nodePoses;
	std::vector<Model::NodePose> oldNodePoses;

	// ── 当たり判定・距離設定 ──
	float collisionOffset = 0.5;

	// ── ダメージ・戦闘ステータス ──
	float attackCoolTimer = 0.0f;
	float avoidCoolDownTimer = 0.0f;

	float randomValue = 0.0f;    // 0〜100 の乱数
	float randomTimer = 0.0f;    // 振り直しまでの時間
	float randomInterval = 1.0f; // 振り直す間隔（秒）

	// ─── 特殊状態移行 ───
	float AcclimateDamage = 0.25; // 適応ダメージ(最大体力から7割りまで減り続ける)
	float changeTime = 0.0f;      // 変身の経過時間
	float changeDulation = 4.0f;  // 変身時間
	bool canStage2 = false;		  // 第2形態に移行できるか
	bool hasStage2 = false;		  // もうすでに進化している
	bool changeingState = false;  // 変身中
	int step = 0;

	enum class ForcedState { 
		None,
		Down,
		DownAir,
		GetUp, 
		Burst,
		Break, 
		Dead,
		DeadAir,
		ChangeStage2,
	};
	ForcedState forcedState = ForcedState::None;
	bool wasBurstTrigger = false;
	bool wasBreak = false;

	// ── ビヘイビアツリー ──
	BehaviorTreeRunner moveBT; // 移動・回避・飛行用
	BehaviorTreeRunner attackBT; // 攻撃用
	BehaviorTreeRunner defenseBT; // 防御用
	float runTimer = 0.0f;
	bool AISwitch = true;

	// ── ビヘイビアツリーエディタ ──
	BehaviorTreeGraph moveGraph;
	BehaviorTreeEditor moveEditor;
	BehaviorTreeGraph attackGraph;
	BehaviorTreeEditor attackEditor;
	BehaviorTreeGraph defenseGraph;
	BehaviorTreeEditor defenseEditor;

	// ── シーケンサー・プレビュー ──
	AnimationSequencer animSequence;
	AnimationSequencerEditor sequencerEditor;
	bool isPreviewMode = false;
	std::string editingState = "";

	// ── 魔法関係 ──
	MagicManager magicManager;
	NormalMagic::NormalMagicConfig normalMagicConfig;
	NormalMagic normalMagic;
	RapidMagic::RapidMagicConfig rapidMagicConfig;
	RapidMagic rapidMagic;
	Stardust::StardustConfig starDustConfig;
	Stardust starDust;
	float magicCoolDownTimer = 0.0f;
	float coolDownValue = 1.0f;				// 通常攻撃魔法のクールダウン
	float fullcChargeCoolDownValue = 3.0f;	// フルチャージショット後のクールダウン
	bool rapidInterval = 0.1f;				// 連射魔法の発射間隔
	float magicRecoverDelay = 0.0f;			// 魔力を回復するまでの遅延
	float interceptRadius = 100.0f;			// 迎撃用の半径
	DirectX::XMFLOAT3 interceptCenterOffset = { 0.0f, 1.0f, 0.0f }; // 迎撃用のオフセット位置
	DirectX::XMFLOAT3 interceptDir = { 0.0f, 0.0f, 0.0f };

	// ── 飛行関係 ──
	float hoverHeightOffset = 5.0f;
	float hoverFollowRate = 1.0f;
	float hoverSwingRange = 3.0f;        // 目標の高さを上下に揺らす幅（±）
	float hoverSwingIntervalMin = 1.0f;  // 揺らす目標を変えるまでの最短時間
	float hoverSwingIntervalMax = 3.0f;  // 揺らす目標を変えるまでの最長時間
	float hoverMinHeight = 2.0f;         // これより下には降りない
	float hoverSwing = 0.0f;             // 今の揺れ量
	float hoverSwingTimer = 0.0f;        // 次に揺れ量を変えるまでの時間

	// ── 演出 ──
	float dissolve = 0.0f; // 死亡時に消える演出
	float dissolveSpeedMultiplier = 0.25f; // ディゾルブ速度の倍率
	float dissolveDuration = 1.0f; // 何秒かけて消えるか
	float dissolveDelay = 2.167f; // 敵が倒れるまでの時間
	float dissolvetimer = 0.0f; // 経過時間
	bool isDissolveStart = false;
	bool deathEffectStarted = false;
	static constexpr const char* DEATH_BONES[] = { "pelvis", "spine_02", "head", "hand_l", "hand_r" };
	std::vector<EffectHandle> deathEffects;
	DirectX::XMFLOAT4 rimLight = { 1, 0.98, 0.49, 3.0f };

	// ── デバッグ発射用フラグ ──
	bool onNormalMagic = false;
	bool onChargeMagic = false;
	bool onRapidMagic = false;
	bool onStarDust = false;

	// ── サウンド ──
	std::unordered_map<std::string, std::unique_ptr<AudioSource>> sounds;

	// ── デバッグGUI表示フラグ ──
	bool showbtEditor = true;
	bool showEnemyParameter = true;
	bool showEnemy = true;
};