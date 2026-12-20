#include "RadialBlur.h"
#include "System/Graphic/GpuResourceUtils.h"

#include <imgui.h>


// 定数バッファ作成
RadialBlur::RadialBlur(ID3D11Device* device)
{
	// 定数バッファを作成
	GpuResourceUtils::CreateConstantBuffer(
		device,
		sizeof(RadialBlurConstantBuffer),
		constantBuffer.GetAddressOf());
}

void RadialBlur::Update(float elapsedTime)
{
	// ONなら設定した値に、OFFなら0へ
	float target = isActive ? radialBlurConstantBuffer.blurRadius : 0.0f;
	currentRadius += (target - currentRadius) * (1.0f - expf(-fadeSpeed * elapsedTime));
}

void RadialBlur::Bind(ID3D11DeviceContext* dc, UINT slot)
{
	// 設定値は残したまま、半径だけ今の値に差し替えて送る
	RadialBlurConstantBuffer data = radialBlurConstantBuffer;
	data.blurRadius = currentRadius;

	dc->UpdateSubresource(constantBuffer.Get(), 0, nullptr, &data, 0, 0);
	dc->PSSetConstantBuffers(slot, 1, constantBuffer.GetAddressOf());
}

void RadialBlur::DrawGUI()
{
	if (ImGui::CollapsingHeader(u8"ラジアルブラー"))
	{
		ImGui::DragFloat2(u8"中心", &radialBlurConstantBuffer.blurCenter.x, 0.1f, 0.0f, 1.0f);
		ImGui::DragFloat(u8"半径", &radialBlurConstantBuffer.blurRadius, 1.0f, 0.001f, 100.0f);
		ImGui::DragInt(u8"サンプル回数", &radialBlurConstantBuffer.blurSampling_count, 1, 0, 100);
		ImGui::DragFloat(u8"マスクの半径", &radialBlurConstantBuffer.blurMaskRadius, 1.0f, 0.0f, 1000.0f);
	}
}