#include "bloom.h"

#include <string>
#include <utility>
#include <algorithm>

#include "System/Graphic/GpuResourceUtils.h"
#include "System/Core/Misc.h"

bloom::bloom(ID3D11Device* device, uint32_t width, uint32_t height)
{
	// フルスクリーン描画用ヘルパーの生成
	bit_block_transfer = std::make_unique<fullscreen_quad>(device);

	// 元解像度の高輝度抽出用フレームバッファを生成（深度バッファは不要なので false）
	glow_extraction = std::make_unique<framebuffer>(device, width, height, false);

	// 6段階（1/1, 1/2, 1/4, 1/8, 1/16, 1/32）のぼかし用フレームバッファを2枚ずつ生成
	for (size_t downsampled_index = 0; downsampled_index < downsampled_count; ++downsampled_index)
	{
		// 1/2から始める
		const uint32_t w = (std::max)(1u, width >> downsampled_index + 1);
		const uint32_t h = (std::max)(1u, height >> downsampled_index + 1);

		// ビットシフト (>> downsampled_index) で縦横解像度を半分ずつ落としていく
		kawase_blur[downsampled_index][0] = std::make_unique<framebuffer>(device, w, h, false);
		kawase_blur[downsampled_index][1] = std::make_unique<framebuffer>(device, w, h, false);
	}

	// コンパイル済みピクセルシェーダー(.cso)の読み込み
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/glow_extraction_ps.cso", glow_extraction_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_downsampling_ps.cso", gaussian_blur_downsampling_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_horizontal_ps.cso", gaussian_blur_horizontal_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_vertical_ps.cso", gaussian_blur_vertical_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_upsampling_ps.cso", gaussian_blur_upsampling_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/kawase_blur_ps.cso", kawase_blur_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/kawase_upsample_ps.cso", kawase_upsample_ps.GetAddressOf());

	HRESULT hr{ S_OK };

	// ラスタライザステートの作成（通常のソリッド描画・背面カリング）
	D3D11_RASTERIZER_DESC rasterizer_desc{};
	rasterizer_desc.FillMode = D3D11_FILL_SOLID;
	rasterizer_desc.CullMode = D3D11_CULL_BACK;
	rasterizer_desc.FrontCounterClockwise = FALSE;
	rasterizer_desc.DepthBias = 0;
	rasterizer_desc.DepthBiasClamp = 0;
	rasterizer_desc.SlopeScaledDepthBias = 0;
	rasterizer_desc.DepthClipEnable = TRUE;
	rasterizer_desc.ScissorEnable = FALSE;
	rasterizer_desc.MultisampleEnable = FALSE;
	rasterizer_desc.AntialiasedLineEnable = FALSE;
	hr = device->CreateRasterizerState(&rasterizer_desc, rasterizer_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

	// 深度ステンシルステートの作成（2Dポストエフェクトなので深度テスト・書き込み共に無効）
	D3D11_DEPTH_STENCIL_DESC depth_stencil_desc{};
	depth_stencil_desc.DepthEnable = FALSE;
	depth_stencil_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	depth_stencil_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	hr = device->CreateDepthStencilState(&depth_stencil_desc, depth_stencil_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

	// ブレンドステートの作成（ブレンド無効：前の描画結果を上書きする）
	D3D11_BLEND_DESC blend_desc{};
	blend_desc.AlphaToCoverageEnable = FALSE;
	blend_desc.IndependentBlendEnable = FALSE;
	blend_desc.RenderTarget[0].BlendEnable = FALSE;
	blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
	blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
	blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
	blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	hr = device->CreateBlendState(&blend_desc, blend_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

	// 定数バッファの作成
	D3D11_BUFFER_DESC buffer_desc{};
	buffer_desc.ByteWidth = sizeof(bloom_constants);
	buffer_desc.Usage = D3D11_USAGE_DEFAULT;
	buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	buffer_desc.CPUAccessFlags = 0;
	buffer_desc.MiscFlags = 0;
	buffer_desc.StructureByteStride = 0;
	hr = device->CreateBuffer(&buffer_desc, nullptr, constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

	// 川瀬ブルーム用の定数バッファ
	buffer_desc.ByteWidth = sizeof(kawase_constants);
	hr = device->CreateBuffer(&buffer_desc, nullptr,
		kawase_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
}

void bloom::make(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* color_map, const RenderState* render_state)
{
	// -------------------------------------------------------------------------
	// 1. 現在のパイプラインステート・バインド済みリソースを一時退避（復元用）
	// -------------------------------------------------------------------------
	ID3D11ShaderResourceView* null_shader_resource_view{}; // SRV解除用のnullptr
	ID3D11ShaderResourceView* cached_shader_resource_views[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	immediate_context->PSGetShaderResources(0, downsampled_count, cached_shader_resource_views);

	Microsoft::WRL::ComPtr<ID3D11DepthStencilState>  cached_depth_stencil_state;
	Microsoft::WRL::ComPtr<ID3D11RasterizerState>  cached_rasterizer_state;
	Microsoft::WRL::ComPtr<ID3D11BlendState>  cached_blend_state;
	FLOAT blend_factor[4];
	UINT sample_mask;
	immediate_context->OMGetDepthStencilState(cached_depth_stencil_state.GetAddressOf(), 0);
	immediate_context->RSGetState(cached_rasterizer_state.GetAddressOf());
	immediate_context->OMGetBlendState(cached_blend_state.GetAddressOf(), blend_factor, &sample_mask);

	Microsoft::WRL::ComPtr<ID3D11Buffer>  cached_constant_buffer;
	immediate_context->PSGetConstantBuffers(8, 1, cached_constant_buffer.GetAddressOf());

	Microsoft::WRL::ComPtr<ID3D11Buffer> cached_kawase_constant_buffer;
	immediate_context->PSGetConstantBuffers(9, 1, cached_kawase_constant_buffer.GetAddressOf());

	ID3D11SamplerState* cached_samplers[5]{};
	immediate_context->PSGetSamplers(0, 5, cached_samplers);

	// -------------------------------------------------------------------------
	// 2. ブルーム処理用のステート・サンプラー・定数バッファをセット
	// -------------------------------------------------------------------------
	immediate_context->OMSetDepthStencilState(depth_stencil_state.Get(), 0);
	immediate_context->RSSetState(rasterizer_state.Get());
	immediate_context->OMSetBlendState(blend_state.Get(), nullptr, 0xFFFFFFFF);

	ID3D11SamplerState* samplers[5] =
	{
		render_state->GetSamplerState(SamplerState::PointWrap),				// [0] POINT
		render_state->GetSamplerState(SamplerState::LinearWrap),			// [1] LINEAR
		render_state->GetSamplerState(SamplerState::AnisotropicWrap),		// [2] ANISOTROPIC
		render_state->GetSamplerState(SamplerState::LinearBorderBlack),		// [3] LINEAR_BORDER_BLACK
		render_state->GetSamplerState(SamplerState::LinearBorderWhite),		// [4] LINEAR_BORDER_WHITE
	};
	immediate_context->PSSetSamplers(0, _countof(samplers), samplers);

	// パラメータを更新してピクセルシェーダーのスロット8番にバインド
	bloom_constants data{};
	data.bloom_extraction_threshold = bloom_extraction_threshold;
	data.bloom_intensity = bloom_intensity;
	data.exposure = exposure;
	immediate_context->UpdateSubresource(constant_buffer.Get(), 0, 0, &data, 0, 0);
	immediate_context->PSSetConstantBuffers(8, 1, constant_buffer.GetAddressOf());

	// -------------------------------------------------------------------------
	// 3. 縮小処理
	// -------------------------------------------------------------------------

	// 輝度抽出：color_map → glow_extraction
	glow_extraction->clear(immediate_context, 0, 0, 0, 1);
	glow_extraction->activate(immediate_context);
	bit_block_transfer->blit(immediate_context, &color_map, 0, 1, glow_extraction_ps.Get());
	glow_extraction->deactivate(immediate_context);
	immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

	// 次の段の縮小元を保存
	framebuffer* prev = glow_extraction.get(); // 次に縮小する画像
	framebuffer* result[downsampled_count]{}; // 結果を保存

	for (size_t level = 0; level < downsampled_count; ++level)
	{
		// 1段上のぼかし済み画像([index - 1][0])を、1/2サイズの[index][0]へダウンサンプリング
		kawase_blur[level][0]->clear(immediate_context, 0, 0, 0, 1);
		kawase_blur[level][0]->activate(immediate_context);
		bit_block_transfer->blit(immediate_context, prev->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_downsampling_ps.Get());
		kawase_blur[level][0]->deactivate(immediate_context);
		immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

		// 川瀬ブラー: [0]と[1]を交互にoffsetで1,2,3
		size_t src = 0, dst = 1;
		for (size_t i = 0; i < kawase_iterations; ++i)
		{
			kawase_constants kc{};
			kc.kawase_offset = static_cast<float>(i + 1);
			immediate_context->UpdateSubresource(kawase_constant_buffer.Get(), 0, 0, &kc, 0, 0);
			immediate_context->PSSetConstantBuffers(9, 1, kawase_constant_buffer.GetAddressOf());

			kawase_blur[level][dst]->clear(immediate_context, 0, 0, 0, 1);
			kawase_blur[level][dst]->activate(immediate_context);
			bit_block_transfer->blit(immediate_context, kawase_blur[level][src]->shader_resource_views[0].GetAddressOf(), 0, 1, kawase_blur_ps.Get());
			kawase_blur[level][dst]->deactivate(immediate_context);
			immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

			std::swap(src, dst);
		}

		// 結果を記録して次の縮小元にする
		result[level] = kawase_blur[level][src].get();
		prev = result[level];
	}

	// -------------------------------------------------------------------------
	// 4. 拡大・合成処理
	// -------------------------------------------------------------------------
	// ※小さい段から１段ずつ２倍に拡大して、上の段に足していく
	framebuffer* acc = result[downsampled_count - 1]; // 一番小さい段から開始
	for (int level = static_cast<int>(downsampled_count) - 2; level >= 0; --level)
	{
		// result[level]出ない方（空いているピンポンバッファ）に書く
		framebuffer* out = (result[level] == kawase_blur[level][0].get()) // 読むようと書くようで切り替えている
			? kawase_blur[level][1].get()  // 完成品なら[0]なら[1]を使う
			: kawase_blur[level][0].get(); // 完成品なら[1]なら[0]を使う

		ID3D11ShaderResourceView* srvs[2] = {
			acc->shader_resource_views[0].Get(), // t0:小さい段（ここまでの合計）-> 2倍に拡大する（blitが画面いっぱいに書き込む処理だから自動的に2倍に引き伸ばされる）
			result[level]->shader_resource_views[0].Get() // t1:今のループで処理している段
		};
		out->clear(immediate_context, 0, 0, 0, 1);
		out->activate(immediate_context);
		bit_block_transfer->blit(immediate_context, srvs, 0, 2, kawase_upsample_ps.Get());
		out->deactivate(immediate_context);
		ID3D11ShaderResourceView* null2[2]{};
		immediate_context->PSSetShaderResources(0, 2, null2);

		acc = out;
	}

	// 1/2の合計をフル解像度のglow_extractionに拡大(ここで強度を掛ける)
	glow_extraction->clear(immediate_context, 0, 0, 0, 1);
	glow_extraction->activate(immediate_context);
	bit_block_transfer->blit(immediate_context,
		acc->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_upsampling_ps.Get());
	glow_extraction->deactivate(immediate_context);
	immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

	// -------------------------------------------------------------------------
	// 5. 退避していたパイプラインステート・リソースの復元
	// -------------------------------------------------------------------------
	immediate_context->PSSetConstantBuffers(8, 1, cached_constant_buffer.GetAddressOf());

	immediate_context->PSSetConstantBuffers(9, 1, cached_kawase_constant_buffer.GetAddressOf());

	immediate_context->OMSetDepthStencilState(cached_depth_stencil_state.Get(), 0);
	immediate_context->RSSetState(cached_rasterizer_state.Get());
	immediate_context->OMSetBlendState(cached_blend_state.Get(), blend_factor, sample_mask);

	// サンプラーを復元し、PSGetSamplersで増加したCOM参照カウントを解放
	immediate_context->PSSetSamplers(0, 5, cached_samplers);
	for (auto& sampler : cached_samplers)
	{
		if (sampler) sampler->Release();
	}

	// SRVを復元し、PSGetShaderResourcesで増加したCOM参照カウントを解放
	immediate_context->PSSetShaderResources(0, downsampled_count, cached_shader_resource_views);
	for (ID3D11ShaderResourceView* cached_shader_resource_view : cached_shader_resource_views)
	{
		if (cached_shader_resource_view) cached_shader_resource_view->Release();
	}
}

void bloom::set_constant_buffer(ID3D11DeviceContext* immediate_context)
{
	// 現在のパラメータで定数バッファを更新し、ピクセルシェーダースロット8番にセット
	bloom_constants data{};
	data.bloom_extraction_threshold = bloom_extraction_threshold;
	data.bloom_intensity = bloom_intensity;
	data.exposure = exposure;
	immediate_context->UpdateSubresource(constant_buffer.Get(), 0, 0, &data, 0, 0);
	immediate_context->PSSetConstantBuffers(8, 1, constant_buffer.GetAddressOf());
}