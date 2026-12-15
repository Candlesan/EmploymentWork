#pragma once
#include <wrl.h>
#include <d3d11.h>
#include <DirectXMath.h>

// 前方宣言
class Camera;

class Fog
{
private:
	struct FogConstantBuffer
	{
		DirectX::XMFLOAT4X4 inverseViewProjection;
		DirectX::XMFLOAT4 cameraPosition;

		DirectX::XMFLOAT4 fogColor = { 0.13f, 0.22f, 0.43f, 1 }; // 霧の色
		float fogDensity		   = 0.03f;			 // 霧の密度
		float fogHeight			   = 0.09f;			 // 霧の基準の高さ
		float fogHeightFalloff	   = 1.71f;			 // 霧の高さ減衰
		float startDistance		   = 0.0f;			 // 霧を出し始める距離
		float fogCutoffDistance    = 500.0f;		 // 霧の遮断距離
		float time				   = 0.0f;			 // 経過時間
		float timeScale			   = 1.0f;			 // 流れる速さ
		float speedScale		   = -0.29f;		 // ノイズの細かさ
	};

public:
	// 定数バッファ作成
	Fog(ID3D11Device* device);

	// 更新処理
	void Update(float elapsedTime, const Camera& camera);

	// GPUに送る
	void Bind(ID3D11DeviceContext* dc, UINT slot);
	
	void DrawGUI();

private:
	Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer;
	FogConstantBuffer fogConstantBuffer;
};
