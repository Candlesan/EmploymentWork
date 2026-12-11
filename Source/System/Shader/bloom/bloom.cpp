#include "bloom.h"

#include<vector>
#include <string>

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
		// ビットシフト (>> downsampled_index) で縦横解像度を半分ずつ落としていく
		gaussian_blur[downsampled_index][0] = std::make_unique<framebuffer>(device, width >> downsampled_index, height >> downsampled_index, false);
		gaussian_blur[downsampled_index][1] = std::make_unique<framebuffer>(device, width >> downsampled_index, height >> downsampled_index, false);
	}

	// コンパイル済みピクセルシェーダー(.cso)の読み込み
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/glow_extraction_ps.cso", glow_extraction_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_downsampling_ps.cso", gaussian_blur_downsampling_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_horizontal_ps.cso", gaussian_blur_horizontal_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_vertical_ps.cso", gaussian_blur_vertical_ps.GetAddressOf());
	GpuResourceUtils::LoadPixelShader(device, "Data/Shader/gaussian_blur_upsampling_ps.cso", gaussian_blur_upsampling_ps.GetAddressOf());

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
		render_state->GetSamplerState(SamplerState::PointWrap),      // [0] POINT
		render_state->GetSamplerState(SamplerState::LinearWrap),     // [1] LINEAR
		render_state->GetSamplerState(SamplerState::LinearWrap),     // [2] ANISOTROPIC
		render_state->GetSamplerState(SamplerState::LinearClamp),    // [3] LINEAR_BORDER_BLACK（端の滲み防止用クランプ）
		render_state->GetSamplerState(SamplerState::LinearClamp),    // [4] LINEAR_BORDER_WHITE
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
	// 3. パス1：元画像(color_map)からしきい値以上の高輝度部分だけを抽出
	// -------------------------------------------------------------------------
	glow_extraction->clear(immediate_context, 0, 0, 0, 1);
	glow_extraction->activate(immediate_context);
	bit_block_transfer->blit(immediate_context, &color_map, 0, 1, glow_extraction_ps.Get());
	glow_extraction->deactivate(immediate_context);
	immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view); // 次の入力で使うためSRVをアンバインド

	// -------------------------------------------------------------------------
	// 4. パス2（0段目）：高輝度画像のダウンサンプリング ＋ 縦横ガウスぼかし
	// -------------------------------------------------------------------------
	// [0][0]へダウンサンプリング描画（0段目は元サイズと同じなので実質コピー＆フィルタリング）
	gaussian_blur[0][0]->clear(immediate_context, 0, 0, 0, 1);
	gaussian_blur[0][0]->activate(immediate_context);
	bit_block_transfer->blit(immediate_context, glow_extraction->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_downsampling_ps.Get());
	gaussian_blur[0][0]->deactivate(immediate_context);
	immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

	// [0][0]を入力に、横方向ガウスぼかしを適用して[0][1]へ出力
	gaussian_blur[0][1]->clear(immediate_context, 0, 0, 0, 1);
	gaussian_blur[0][1]->activate(immediate_context);
	bit_block_transfer->blit(immediate_context, gaussian_blur[0][0]->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_horizontal_ps.Get());
	gaussian_blur[0][1]->deactivate(immediate_context);
	immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

	// [0][1]を入力に、縦方向ガウスぼかしを適用して[0][0]へ書き戻す（ピンポン処理）
	gaussian_blur[0][0]->clear(immediate_context, 0, 0, 0, 1);
	gaussian_blur[0][0]->activate(immediate_context);
	bit_block_transfer->blit(immediate_context, gaussian_blur[0][1]->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_vertical_ps.Get());
	gaussian_blur[0][0]->deactivate(immediate_context);
	immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

	// -------------------------------------------------------------------------
	// 5. パス3（1～5段目）：1つ前の段を半分に縮小しながら縦横ガウスぼかしを連鎖
	// -------------------------------------------------------------------------
	for (size_t downsampled_index = 1; downsampled_index < downsampled_count; ++downsampled_index)
	{
		// 1段上のぼかし済み画像([index - 1][0])を、1/2サイズの[index][0]へダウンサンプリング
		gaussian_blur[downsampled_index][0]->clear(immediate_context, 0, 0, 0, 1);
		gaussian_blur[downsampled_index][0]->activate(immediate_context);
		bit_block_transfer->blit(immediate_context, gaussian_blur[downsampled_index - 1][0]->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_downsampling_ps.Get());
		gaussian_blur[downsampled_index][0]->deactivate(immediate_context);
		immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

		// 横方向ガウスぼかし → [index][1]へ出力
		gaussian_blur[downsampled_index][1]->clear(immediate_context, 0, 0, 0, 1);
		gaussian_blur[downsampled_index][1]->activate(immediate_context);
		bit_block_transfer->blit(immediate_context, gaussian_blur[downsampled_index][0]->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_horizontal_ps.Get());
		gaussian_blur[downsampled_index][1]->deactivate(immediate_context);
		immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);

		// 縦方向ガウスぼかし → [index][0]へ書き戻す
		gaussian_blur[downsampled_index][0]->clear(immediate_context, 0, 0, 0, 1);
		gaussian_blur[downsampled_index][0]->activate(immediate_context);
		bit_block_transfer->blit(immediate_context, gaussian_blur[downsampled_index][1]->shader_resource_views[0].GetAddressOf(), 0, 1, gaussian_blur_vertical_ps.Get());
		gaussian_blur[downsampled_index][0]->deactivate(immediate_context);
		immediate_context->PSSetShaderResources(0, 1, &null_shader_resource_view);
	}

	// -------------------------------------------------------------------------
	// 6. パス4：6段階すべてのぼかし画像を合成（アップサンプリング）
	// -------------------------------------------------------------------------
	// 最初に高輝度抽出で使った glow_extraction バッファを再利用して最終結果を書き込む
	glow_extraction->clear(immediate_context, 0, 0, 0, 1);
	glow_extraction->activate(immediate_context);

	// 6段階分のぼかし済みSRV([0][0] ～ [5][0])を配列にまとめてシェーダースロット0～5へ同時入力
	std::vector<ID3D11ShaderResourceView*> shader_resource_views;
	for (size_t downsampled_index = 0; downsampled_index < downsampled_count; ++downsampled_index)
	{
		shader_resource_views.push_back(gaussian_blur[downsampled_index][0]->shader_resource_views[0].Get());
	}

	// テクスチャを合成する
	bit_block_transfer->blit(immediate_context, shader_resource_views.data(), 0, downsampled_count, gaussian_blur_upsampling_ps.Get());
	glow_extraction->deactivate(immediate_context);

	// downsampled_count分解放する
	ID3D11ShaderResourceView* null_srvs[downsampled_count]{};
	immediate_context->PSSetShaderResources(0, downsampled_count, null_srvs);

	// -------------------------------------------------------------------------
	// 7. 退避していたパイプラインステート・リソースの復元
	// -------------------------------------------------------------------------
	immediate_context->PSSetConstantBuffers(8, 1, cached_constant_buffer.GetAddressOf());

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