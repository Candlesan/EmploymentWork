#include "ColorFilter.h"
#include "System/Graphic/GpuResourceUtils.h"
#include <imgui.h>


// コンストラクタ
ColorFilter::ColorFilter(ID3D11Device* device)
{
	// 定数バッファを作成
	GpuResourceUtils::CreateConstantBuffer(
		device,
		sizeof(ColorFilterConstantBuffer),
		color_filter_constant_buffer.GetAddressOf());
}

// スロットにセットする
void ColorFilter::Bind(ID3D11DeviceContext* dc, UINT slot)
{
	ColorFilterConstantBuffer filter{};
	filter.hueShift = color_filter_parameter.x;
	filter.saturation = color_filter_parameter.y;
	filter.brightness = color_filter_parameter.z;
	filter.splitStrength = splitStrength;
	filter.shadowColor = shadowColor;
	filter.highlightColor = highlightColor;

	dc->UpdateSubresource(color_filter_constant_buffer.Get(), 0, nullptr, &filter, 0, 0);
	dc->PSSetConstantBuffers(slot, 1, color_filter_constant_buffer.GetAddressOf());
}

void ColorFilter::DrawGUI()
{
	if (ImGui::CollapsingHeader(u8"カラーフィルター"))
	{
		ImGui::DragFloat(u8"色彩", &color_filter_parameter.x, 0.01f, 0.0f, 360.0f);
		ImGui::DragFloat(u8"彩度", &color_filter_parameter.y, 0.01f, 0.0f, 2.0f);
		ImGui::DragFloat(u8"明度", &color_filter_parameter.z, 0.01f, 0.0f, 2.0f);
		ImGui::DragFloat(u8"スプリットトーンの強さ", &splitStrength, 0.01f);
		ImGui::ColorEdit4(u8"暗部の色", &shadowColor.x);
		ImGui::ColorEdit4(u8"明部の色", &highlightColor.x);
	}
}