#include "Fog.h"
#include "System/Graphic/GpuResourceUtils.h"
#include "GamePlay/Object/Camera/Camera.h"

#include <imgui.h>


// コンストラクタ
Fog::Fog(ID3D11Device* device)
{
	// フォグ用定数バッファ
	GpuResourceUtils::CreateConstantBuffer(
		device,
		sizeof(FogConstantBuffer),
		constantBuffer.GetAddressOf());
}

// 更新処理
void Fog::Update(float elapsedTime, const Camera& camera)
{
	DirectX::XMMATRIX P = DirectX::XMLoadFloat4x4(&camera.GetProjection());
	DirectX::XMMATRIX V = DirectX::XMLoadFloat4x4(&camera.GetView());

	// カメラの逆行列を計算する
	DirectX::XMStoreFloat4x4(&fogConstantBuffer.inverseViewProjection, DirectX::XMMatrixInverse(nullptr, V * P));

	// カメラ位置
	const DirectX::XMFLOAT3& eye = camera.GetEye();
	fogConstantBuffer.cameraPosition = { eye.x, eye.y, eye.z, 1.0f };

	// 流れる速さ
	fogConstantBuffer.time += elapsedTime;
}

// GPUに送る
void Fog::Bind(ID3D11DeviceContext* dc, UINT slot)
{
	dc->UpdateSubresource(constantBuffer.Get(), 0, nullptr, &fogConstantBuffer, 0, 0);
	dc->PSSetConstantBuffers(slot, 1, constantBuffer.GetAddressOf());
}

void Fog::DrawGUI()
{
	if (ImGui::CollapsingHeader(u8"霧"))
	{
		ImGui::ColorEdit4(u8"霧の色", &fogConstantBuffer.fogColor.x);
		ImGui::DragFloat(u8"霧の密度", &fogConstantBuffer.fogDensity, 0.01f);
		ImGui::DragFloat(u8"霧の基準の高さ", &fogConstantBuffer.fogHeight, 0.01f);
		ImGui::DragFloat(u8"霧の高さ減衰", &fogConstantBuffer.fogHeightFalloff, 0.01f);
		ImGui::DragFloat(u8"霧を出し始める距離", &fogConstantBuffer.startDistance, 0.01f);
		ImGui::DragFloat(u8"霧の遮断距離", &fogConstantBuffer.fogCutoffDistance, 0.01f);
		ImGui::DragFloat(u8"経過時間", &fogConstantBuffer.timeScale, 0.01f);
		ImGui::DragFloat(u8"ノイズの細かさ", &fogConstantBuffer.speedScale, 0.01f);
	}
}