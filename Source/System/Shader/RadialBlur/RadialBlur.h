#pragma once
#include <wrl.h>
#include <d3d11.h>
#include <DirectXMath.h>

class RadialBlur
{
private:
	struct RadialBlurConstantBuffer
	{
		float blurRadius = 100.0f;						// ブラーの範囲
		int blurSampling_count = 28;					// 暈す回数
		DirectX::XMFLOAT2 blurCenter = { 0.5f, 0.5f };  // 中心1
		float blurMaskRadius = 1000;						//	centerからの指定の範囲はブラーを適応しないようにする
		DirectX::XMFLOAT3 pad;
	};
public:
	RadialBlur(ID3D11Device* device);

	void Update(float elapsedTime);

	void Bind(ID3D11DeviceContext* dc, UINT slot);

	void DrawGUI();

	void SetActive(bool active) { isActive = active; }
private:
	Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer;
	RadialBlurConstantBuffer radialBlurConstantBuffer;

	bool isActive = false;
	float currentRadius = 0.0f; // 今の半径
	float fadeSpeed = 6.0f; // 切り替わる速さ
};
