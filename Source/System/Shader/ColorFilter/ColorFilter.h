#pragma once
#include <wrl.h>
#include <d3d11.h>
#include <DirectXMath.h>

class ColorFilter
{
private:
	// カラーフィルター
	struct ColorFilterConstantBuffer
	{
		float	hueShift;	// 色相調整
		float	saturation;	// 彩度調整
		float	brightness;	// 明度調整
		float	splitStrength; // スプリットトーンの強さ
		DirectX::XMFLOAT4 shadowColor; // 暗部の色
		DirectX::XMFLOAT4 highlightColor; // 明部の色
	};

public:
	// 定数バッファを作成
	ColorFilter(ID3D11Device* device);

	// GPUに送る
	void Bind(ID3D11DeviceContext* dc, UINT slot);

	void DrawGUI();

private:
	Microsoft::WRL::ComPtr<ID3D11Buffer> color_filter_constant_buffer;

	DirectX::XMFLOAT4 color_filter_parameter{ 0.0f, 1.1f, 1.0f, 0.0f };

	float	splitStrength = 0.15; // スプリットトーンの強さ
	DirectX::XMFLOAT4 shadowColor{ 0.82, 0.83f, 0.55f, 1.0f };
	DirectX::XMFLOAT4 highlightColor{ 0.79f, 0.65f, 0.13f, 1.0f };
};