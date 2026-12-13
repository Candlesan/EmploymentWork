#pragma once

#include <memory>
#include <d3d11.h>
#include <wrl.h>

#include "System/Shader/framebuffer/framebuffer.h"
#include "System/Shader/fullscreen_quad/fullscreen_quad.h"
#include "System/Graphic/RenderState.h"

class bloom
{
public:
	bloom(ID3D11Device* device, uint32_t width, uint32_t height);
	~bloom() = default;

	// GPUリソースを保持するためコピー・ムーブは禁止
	bloom(const bloom&) = delete;
	bloom& operator =(const bloom&) = delete;
	bloom(bloom&&) noexcept = delete;
	bloom& operator =(bloom&&) noexcept = delete;

	// ブルームテクスチャの生成（高輝度抽出 → 6段階の縮小＆縦横ぼかし → 拡大合成）
	void make(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* color_map, const RenderState* render_state);

	// 最終的に合成されたブルームテクスチャのSRVを取得（最終パスでの加算合成用）
	ID3D11ShaderResourceView* shader_resource_view() const
	{
		return glow_extraction->shader_resource_views[0].Get();
	}

	// 最終合成シェーダー側でも強度や露出を参照できるよう、定数バッファをスロット8にセットする
	void set_constant_buffer(ID3D11DeviceContext* immediate_context);

	// デバッグ用：高輝度抽出直後（または最終合成後）のテクスチャを取得
	ID3D11ShaderResourceView* get_glkow_extraction() const
	{
		return glow_extraction->shader_resource_views[0].Get();
	}
	// デバッグ用：指定した解像度段(index)と縦横パス(pass: 0=縮小/縦後, 1=横後)のテクスチャを取得
	ID3D11ShaderResourceView* get_gaussian_blur(size_t index, size_t pass) const
	{
		return kawase_blur[index][pass]->shader_resource_views[0].Get();
	}

public:
	float bloom_extraction_threshold = 0.57f; // 発光として抽出する輝度のしきい値
	float bloom_intensity = 1.0f;             // ブルームの強度（光の広がりの強さ）
	float exposure = 0.45f;                   // 露出補正値（トーンマッピング・輝度調整用）
	static const size_t downsampled_count = 5; // ぼかし処理を行う縮小段階数（1/1 ～ 1/32 の6段階）
	static const size_t kawase_iterations = 3; // 各段のブラー回数

private:
	std::unique_ptr<fullscreen_quad> bit_block_transfer; // 画面全体へのポストプロセス描画用クワッド
	std::unique_ptr<framebuffer> glow_extraction;        // 高輝度抽出用（兼・最終アップサンプリング出力先）FBO

	// 各縮小段階(6段階) × ピンポン用(2枚: [0]縮小&縦ぼかし結果 / [1]横ぼかし一時バッファ) のFBO
	std::unique_ptr<framebuffer> kawase_blur[downsampled_count][2];

	// ブルームの各工程で使用するピクセルシェーダー群
	Microsoft::WRL::ComPtr<ID3D11PixelShader> glow_extraction_ps;            // 高輝度抽出シェーダー
	Microsoft::WRL::ComPtr<ID3D11PixelShader> gaussian_blur_downsampling_ps; // 縮小（ダウンサンプリング）シェーダー
	Microsoft::WRL::ComPtr<ID3D11PixelShader> gaussian_blur_horizontal_ps;   // 横方向ガウスぼかしシェーダー
	Microsoft::WRL::ComPtr<ID3D11PixelShader> gaussian_blur_vertical_ps;     // 縦方向ガウスぼかしシェーダー
	Microsoft::WRL::ComPtr<ID3D11PixelShader> gaussian_blur_upsampling_ps;   // 全段階の拡大合成（アップサンプリング）シェーダー

	// ポストプロセス描画専用のパイプラインステート
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_stencil_state; // 深度テスト無効ステート
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_state;       // 背面カリング・ソリッド描画ステート
	Microsoft::WRL::ComPtr<ID3D11BlendState> blend_state;                 // アルファブレンド無効（上書き）ステート

	// 川瀬式ブルーム用の変数
	Microsoft::WRL::ComPtr<ID3D11PixelShader> kawase_blur_ps;

	struct kawase_constants
	{
		float kawase_offset;
		float pad[3];
	};
	Microsoft::WRL::ComPtr<ID3D11Buffer> kawase_constant_buffer; // b9
	Microsoft::WRL::ComPtr<ID3D11PixelShader> kawase_upsample_ps;

	// GPU（ピクセルシェーダー）へ送る定数バッファ構造体（16バイトアライメント）
	struct bloom_constants
	{
		float bloom_extraction_threshold;
		float bloom_intensity;
		float exposure;
		float something; // 16バイト境界に合わせるためのパディング変数
	};
	Microsoft::WRL::ComPtr<ID3D11Buffer> constant_buffer;
};