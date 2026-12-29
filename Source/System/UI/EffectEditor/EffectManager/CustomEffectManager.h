#pragma once
#include "System/Graphic/RenderContext.h"
#include "System/UI/EffectEditor/EffectConfig.h"
#include "System/UI/EffectEditor/EffectManager/CustomEffect.h"
#include "System/Renderer/Light/Light.h"

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <DirectXMath.h>

using EffectHandle = int; // 0は無効になる
constexpr EffectHandle InvalidEffect = 0;

class CustomEffectManager
{
public:
	// シングルトン
	static CustomEffectManager& Instance()
	{
		static CustomEffectManager instance;
		return instance;
	}

	// 初期化
	void Initialize(ID3D11Device* device);

	// Jsonファイルの読み込み/キャッシュ
	void LoadEffectConfig(const std::string& effectName, const std::string& filePath);

	// エフェクト再生関数
	EffectHandle PlayEffect(const std::string& effectName,
		DirectX::XMFLOAT3 position, DirectX::XMFLOAT3 angle, DirectX::XMFLOAT3 scale);

	// 常駐エフェクトを取得する
	CustomEffect* GetOrCreateResident(const std::string& effectName);

	// 常駐エフェクトを使って指定位置に1回だけ発生させる
	void PlayBurst(const std::string& effectName,
		DirectX::XMFLOAT3 position, DirectX::XMFLOAT3 angle, DirectX::XMFLOAT3 scale);

	// 更新処理
	void Update(float elapsedTime);

	// 描画処理
	void Render(RenderContext& rc);
	void RenderMeshVFX(ModelRenderer* modelRenderer);
	void RenderDistortion(ModelRenderer* modelRenderer);

	// 全部クリア
	void Clear();
	// 再生中のエフェクトだけ全部消す（読み込んだ設定は残す）
	void StopAll();

	// 設定済みにのエフェクトをインスタンス化してポインタを返す関数
	std::unique_ptr<CustomEffect> CreateEffect(const std::string& effectName);

	// ライトを集める関数
	void CollectLights(LightManager& lightManager) const;

	// 便利機能

	 // 事前にエフェクトを読み込んでおく
	void Prewarm(const std::string& effectName, int count);

	// 指定したハンドルのエフェクトが今も生きているかを調べる関数
	bool Exists(EffectHandle handle) const;

	// 停止関数
	void Stop(EffectHandle handle);

	// エフェクトの再読み込み
	void ReloadByPath(const std::string& savePath);

	// 削除時にフェードアウトする
	void DeathTriggerFade(EffectHandle handle);

	// 消えかけの時に入力すると元に戻す
	void AvoidTriggerFade(EffectHandle handle);

	// セッター
	void SetPosition(EffectHandle handle, const DirectX::XMFLOAT3& position);
	void SetAngle(EffectHandle handle, const DirectX::XMFLOAT3& angle);
	void SetScale(EffectHandle handle, const DirectX::XMFLOAT3& scale);

private:
	CustomEffectManager() = default;
	~CustomEffectManager() { Clear(); }

private:
	ID3D11Device* device;

	std::unordered_map<std::string, EffectConfig> effectConfigs; // キャッシュ用の箱
	std::unordered_map<std::string, std::unique_ptr<CustomEffect>> residentEffects; // 常駐エフェクト

	// Effekseerみたいにハンドルに変更
	std::map<EffectHandle, std::unique_ptr<CustomEffect>> activeEffects;
	EffectHandle nextHandle = 1;

	// 終わったエフェクトを名前ごとに溜めておく
	std::unordered_map<std::string, std::vector<std::unique_ptr<CustomEffect>>> pool; // 再生が終わって使っていないエフェクトを覚えておく変数
	std::unordered_map<EffectHandle, std::string> activeNames; // 終わったエフェクトをどの名前のpoolに戻すかを覚えておく変数

	std::unordered_map<std::string, std::string> effectPaths; // キー・ファイルのパス
};
