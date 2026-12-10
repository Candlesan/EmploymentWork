#pragma once

#include "System/Shader/Shader.h"

class meshVFX : public Shader
{
public:
	meshVFX(ID3D11Device* device);
	~meshVFX() override = default;

	// 開始処理
	void Begin(const RenderContext& rc) override;

	// 更新処理
	void Update(const RenderContext& rc, const Model::Mesh& mesh) override;

	// 終了処理
	void End(const RenderContext& rc) override;


	// ゲッターセッター
	void SetColor(DirectX::XMFLOAT4 c) { vfxColor = c; }
	void SetBlendMode(int mode) { blendMode = mode; }
	void SetUvOffset(DirectX::XMFLOAT2 offset) { uvOffset = offset; }
	void SetNoiseUvOffset(DirectX::XMFLOAT2 offset) { noiseUvOffset = offset; } 
	void SetDistortionPower(float power) { distortionPower = power; } 

	void SetWorldTransForm(DirectX::XMFLOAT4X4& transform) { worldTransform = transform; }

	void SetCurrentTextures(ID3D11ShaderResourceView* srv, ID3D11ShaderResourceView* noiseSrv)
	{
		shaderResourceView = srv;
		noiseShaderResourceView = noiseSrv;
	}

	void SetUseVertexColor(bool use) { useVertexColor = use ? 1.0f : 0.0f; }
	float useVertexColor = 0.0f;

	void SetDistortionPass(bool b) { isDistortionPass = b; }
	void SetScreenDistortionPower(float p) { screenDistortionPower = p; }
private:
	// シーン定数バッファ
	struct CBScene
	{
		DirectX::XMFLOAT4X4 viewProjection;
		DirectX::XMFLOAT4 lightDirection;
		DirectX::XMFLOAT4 lightColor;
		DirectX::XMFLOAT4 cameraPosition;
		DirectX::XMFLOAT4X4 inverseView;
	};

	struct meshVFXCB
	{
		DirectX::XMFLOAT4X4 worldViewProjection; // WVP行列
		DirectX::XMFLOAT4   vfxColor;            // メインカラー
		DirectX::XMFLOAT2   uvOffset;            // UVオフセット
		DirectX::XMFLOAT2   noiseUvOffset;	     // 歪みのオフセット
		float               distortionPower;	 // 歪みの強さ
		float				useVertexColor;  
		float				screenDistortionPower;
		float				padding;      
		DirectX::XMFLOAT3   cameraPosition;		 // カメラの位置
		float				padding2;
	};

	Microsoft::WRL::ComPtr<ID3D11VertexShader>		vertexShader;
	Microsoft::WRL::ComPtr<ID3D11PixelShader>		pixelShader;
	Microsoft::WRL::ComPtr<ID3D11InputLayout>		inputLayout;
	Microsoft::WRL::ComPtr<ID3D11Buffer>			meshVFXConstantBuffer;

	// トレイル
	D3D11_TEXTURE2D_DESC trail_texture2d_desc;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaderResourceView;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> noiseShaderResourceView;

	DirectX::XMFLOAT4X4 worldTransform = {
		1, 0, 0, 0,
		0, 1, 0, 0,
		0, 0, 1, 0,
		0, 0, 0, 1
	};

	DirectX::XMFLOAT4 vfxColor = { 1.0f, 1.0f, 1.0f, 1.0f }; // メインカラー
	DirectX::XMFLOAT2 uvOffset = { 0.0f, 0.0f };			 // UVオフセット

	ID3D11Device* device = nullptr; // テクスチャ再ロード用に保持

	// UV歪み
	DirectX::XMFLOAT2 noiseUvOffset = { 0.0f, 0.0f };
	float distortionPower = 0.0f; // 歪みの強さ
	int blendMode = 0;

	Microsoft::WRL::ComPtr<ID3D11PixelShader> distortionPixelShader;
	bool isDistortionPass = false;
	float screenDistortionPower = 0.0f; // 画面の歪みの強さ
};