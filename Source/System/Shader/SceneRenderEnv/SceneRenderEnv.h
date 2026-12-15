#pragma once
#include "System/Graphic/RenderContext.h"
#include "System/Renderer/Light/Light.h"

#include <memory>
#include <functional>
#include <DirectXMath.h>

class SkyMap;
class fullscreen_quad;
class framebuffer;
class bloom;
class Fog;

class SceneRenderEnv
{
private:
	// カラーフィルター
	struct ColorFilter
	{
		float	hueShift;	// 色相調整
		float	saturation;	// 彩度調整
		float	brightness;	// 明度調整
		float	splitStrength; // スプリットトーンの強さ
		DirectX::XMFLOAT4 shadowColor; // 暗部の色
		DirectX::XMFLOAT4 highlightColor; // 明部の色
	};
	Microsoft::WRL::ComPtr<ID3D11Buffer> color_filter_constant_buffer;
	DirectX::XMFLOAT4 color_filter_parameter{ 0.0f, 1.1f, 1.0f, 0.0f };

	float	splitStrength = 0.15; // スプリットトーンの強さ
	DirectX::XMFLOAT4 shadowColor{ 0.82, 0.83f, 0.55f, 1.0f };
	DirectX::XMFLOAT4 highlightColor{ 0.79f, 0.65f, 0.13f, 1.0f };

	// ソフトパーティクル
	struct SoftParticle
	{
		float projA; // 深度を距離に戻す用
		float projB; 
		float SoftDistance; // 何メートル掛けて薄くするか
		float pad;
	};
	Microsoft::WRL::ComPtr<ID3D11Buffer> softParticleConstantBuffer;
	float softDistance = 1.0f;

public:
	SceneRenderEnv();
	~SceneRenderEnv();

	void Initialize();
	void SkyRender(const RenderContext& rc);

	void Update(float elapsedTime);

	// 影描画
	void RenderStageShadow(const DirectX::XMFLOAT3& volumeMin,
						   const DirectX::XMFLOAT3& volumeMax,
		                   const std::function<void(const RenderContext&)>& drawCasters);

	// エフェクト描画
	void RenderEffect(const RenderContext& rc, const std::function<void()>& drawFunc);

	// 歪み描画
	void RenderDistortion(const RenderContext& rc, const std::function<void()>& drawFunc);

	void DrawGUI();

	void OnResize(float w, float h);

	// ポストエフェクト
	void BeginScene(const RenderContext& rc); // 開始
	void EndScene(const RenderContext& rc);   // 終了
	void Present(const RenderContext& rc);    // 描画

	// ゲッター・セッター
	void SetupRenderContext(RenderContext& rc);
	LightManager& GetLightManager() { return lightManager; }
	float GetStageRadius() const { return stageRadius; }
	void InvalidateShadow() { stageShadowRendered = false; }

private:
	DirectX::XMFLOAT3 CalcLightDirection() const;

private:
	std::unique_ptr<SkyMap> skyMap; // スカイマップ

	// PBR調整用
	float pbrMetalness = 0.0f;
	float pbrRoughness = -0.2f;
	float ambientIntensity = 0.01f;

	// ライト
	LightManager lightManager;
	float lightYaw = 35.769f;   // 方位角（度）  0〜360
	float lightPitch = 60.731;  // 仰角（度）   0=地平線, 90=真上

	// シャドウマップ
	ShadowMapData stageShadowData;
	float stageShadowAttenuation = 0.0f;
	float stageShadowBias = 0.006f;
	DirectX::XMFLOAT4X4 stageLightViewProjection{};
	float stageRadius = 0.0f;
	bool stageShadowRendered = false;

	// ポストエフェクト
	std::unique_ptr<framebuffer> framebuffers[3];
	Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_shaders[3];
	std::unique_ptr<fullscreen_quad> bit_block_transfer;

	// ブルーム
	std::unique_ptr<bloom> bloomer;
	float bloom_extraction = 4.16f;
	float bloom_intensity  = 1.32f;
	float bloom_exposure   = 2.0f;

	// 霧
	std::unique_ptr<Fog> fog;
};