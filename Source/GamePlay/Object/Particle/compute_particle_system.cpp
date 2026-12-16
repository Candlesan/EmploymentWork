#include "compute_particle_system.h"

// 全インスタンスで共有するシェーダー
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::init_shader;
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::emit_shader;
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::update_shader;
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::begin_frame_shader;
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::end_frame_shader;
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::sort_b2_shader;
Microsoft::WRL::ComPtr<ID3D11ComputeShader>  compute_particle_system::sort_c2_shader;
Microsoft::WRL::ComPtr<ID3D11VertexShader>   compute_particle_system::vertex_shader;
Microsoft::WRL::ComPtr<ID3D11GeometryShader> compute_particle_system::geometry_shader;
Microsoft::WRL::ComPtr<ID3D11PixelShader>    compute_particle_system::pixel_shader;
Microsoft::WRL::ComPtr<ID3D11VertexShader> compute_particle_system::trail_vertex_shader;
Microsoft::WRL::ComPtr<ID3D11PixelShader> compute_particle_system::trail_pixel_shader;

compute_particle_system::compute_particle_system(ID3D11Device* device, UINT particles_count,
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shader_resource_view, DirectX::XMUINT2 split_count)
{
	HRESULT hr;
	// パーティクル数をスレッド数に合わせて制限
	num_particles = ((particles_count + (NumParticleThread - 1)) / NumParticleThread) * NumParticleThread;
	num_emit_particles = min(num_particles, 10000);
	texture_split_count = split_count;
	one_shot_initialize = false;

	//	バイトニックソートの仕様上、2の累乗にしておく必要があるためパーティクル数を補正
	float	f_exponent = log2f(static_cast<float>(particles_count));
	int		exponent = static_cast<int>(ceilf(f_exponent) + 0.5f);

	// updateと同じ順番で、ステップを並べる
	for (UINT i = 0; i < exponent; ++i)
	{
		UINT increment = 1 << i;
		for (UINT j = 0; j < i + 1; ++j)
		{
			bitonic_sort_constants constant{};
			constant.increment = increment;
			constant.direction = 2 << i;

			SortStep step;
			step.useC2 = (increment <= BitonicSortC2Thread);
			step.groups = step.useC2
				? num_emit_particles / 2 / BitonicSortC2Thread
				: num_emit_particles / 2 / BitonicSortB2Thread;

			// 中身を最初に入れて作る
			D3D11_BUFFER_DESC desc{};
			desc.ByteWidth = sizeof(bitonic_sort_constants); // 16の倍数になっているかを確認
			desc.Usage = D3D11_USAGE_IMMUTABLE; // 後から書き換えないから
			desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			D3D11_SUBRESOURCE_DATA data{ &constant };
			device->CreateBuffer(&desc, &data, step.constantbuffer.GetAddressOf());

			sortSteps.push_back(step);

			if (step.useC2) break; // c2を使ったらこの段階は終わり
			increment /= 2;
		}
	}

	particles_count = static_cast<UINT>(pow(2, exponent) + 0.5f);
	particles_count = max(min(particles_count, 1 << 27), 1 << 7);

	// 定数バッファ
	{
		D3D11_BUFFER_DESC buffer_desc{};
		buffer_desc.Usage = D3D11_USAGE_DEFAULT;
		buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		buffer_desc.CPUAccessFlags = 0;
		buffer_desc.MiscFlags = 0;
		buffer_desc.StructureByteStride = 0;
		{
			buffer_desc.ByteWidth = sizeof(common_constants);
			hr = device->CreateBuffer(&buffer_desc, nullptr, common_constant_buffer.GetAddressOf());
			_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
		}

		{
			buffer_desc.ByteWidth = sizeof(bitonic_sort_constants);
			hr = device->CreateBuffer(&buffer_desc, nullptr, bitonic_sort_constant_buffer.GetAddressOf());
			_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
		}
	}

	//	パーティクルバッファ生成
	{
		D3D11_BUFFER_DESC desc = {};
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
		desc.ByteWidth = sizeof(particle_data) * num_particles;
		desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
		desc.StructureByteStride = sizeof(particle_data);
		desc.Usage = D3D11_USAGE_DEFAULT;
		hr = device->CreateBuffer(&desc, nullptr, particle_data_buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

		hr = device->CreateShaderResourceView(particle_data_buffer.Get(), nullptr, particle_data_shader_resource_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
		hr = device->CreateUnorderedAccessView(particle_data_buffer.Get(), nullptr, particle_data_unordered_access_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
	}

	//	パーティクルヘッダーバッファ
	{
		D3D11_BUFFER_DESC desc = {};
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
		desc.ByteWidth = sizeof(particle_header) * num_particles;
		desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
		desc.StructureByteStride = sizeof(particle_header);
		desc.Usage = D3D11_USAGE_DEFAULT;
		hr = device->CreateBuffer(&desc, nullptr, particle_header_buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

		hr = device->CreateShaderResourceView(particle_header_buffer.Get(), nullptr, particle_header_shader_resource_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
		hr = device->CreateUnorderedAccessView(particle_header_buffer.Get(), nullptr, particle_header_unordered_access_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
	}

	//	パーティクルの生成/破棄番号をため込むバッファ生成
	{
		D3D11_BUFFER_DESC desc = {};
		desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
		desc.ByteWidth = sizeof(UINT) * num_particles;
		desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
		desc.StructureByteStride = sizeof(UINT);
		desc.Usage = D3D11_USAGE_DEFAULT;
		hr = device->CreateBuffer(&desc, nullptr, particle_append_consume_buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

		//	Append/Consumeを利用する場合はビュー側にフラグを立てる
		D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
		uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
		uav_desc.Format = DXGI_FORMAT_UNKNOWN;
		uav_desc.Buffer.FirstElement = 0;
		uav_desc.Buffer.NumElements = num_particles;
		uav_desc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_APPEND;
		hr = device->CreateUnorderedAccessView(particle_append_consume_buffer.Get(), &uav_desc, particle_append_consume_unordered_access_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
	}

	//	パーティクルエミット用バッファ生成
	{
		D3D11_BUFFER_DESC desc = {};
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		desc.ByteWidth = sizeof(emit_particle_data) * num_emit_particles;
		desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
		desc.StructureByteStride = sizeof(emit_particle_data);
		desc.Usage = D3D11_USAGE_DEFAULT;
		hr = device->CreateBuffer(&desc, nullptr, particle_emit_buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

		hr = device->CreateShaderResourceView(particle_emit_buffer.Get(), nullptr, particle_emit_shader_resource_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
	}

	// トレイルの位置履歴バッファ
	{
		D3D11_BUFFER_DESC desc = {};
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
		desc.ByteWidth = sizeof(DirectX::XMFLOAT4) * num_particles * MaxTrailPoints; // パーティクルの数×点の数
		desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
		desc.StructureByteStride = sizeof(DirectX::XMFLOAT4);
		desc.Usage = D3D11_USAGE_DEFAULT;

		hr = device->CreateBuffer(&desc, nullptr, trail_history_buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

		hr = device->CreateShaderResourceView(trail_history_buffer.Get(), nullptr, trail_history_srv.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
		hr = device->CreateUnorderedAccessView(trail_history_buffer.Get(), nullptr, trail_history_uav.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
	}

	//	パーティクルの更新・描画数の削減のためのバッファ
	{
		D3D11_BUFFER_DESC desc = {};
		desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
		desc.ByteWidth = DrawIndirectSize;
		desc.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS | D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
		desc.Usage = D3D11_USAGE_DEFAULT;

		//	メモリ初期化
		D3D11_SUBRESOURCE_DATA initialize_data = {};
		std::vector<UINT>	initialize_buffer(desc.ByteWidth / sizeof(UINT));
		memset(initialize_buffer.data(), 0, initialize_buffer.size() * sizeof(UINT));
		{
			//	初期値設定
			draw_indirect* draw_data = reinterpret_cast<draw_indirect*>(initialize_buffer.data() + DrawIndirectOffset / sizeof(UINT));
			draw_data->vertex_count_per_instance = num_particles;
			draw_data->instance_count = 1;
			draw_data->start_vertex_location = 0;
			draw_data->start_instance_location = 0;
		}
		initialize_data.pSysMem = initialize_buffer.data();
		initialize_data.SysMemPitch = desc.ByteWidth;

		hr = device->CreateBuffer(&desc, &initialize_data, indirect_data_buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));

		//	ByteAddressBufferとしてUAVを生成
		D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
		uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
		uav_desc.Format = DXGI_FORMAT_R32_TYPELESS;
		uav_desc.Buffer.FirstElement = 0;
		uav_desc.Buffer.NumElements = desc.ByteWidth / sizeof(UINT);
		uav_desc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
		hr = device->CreateUnorderedAccessView(indirect_data_buffer.Get(), &uav_desc, indirect_data_unordered_access_view.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), HRTrace(hr));
	}

	if (!init_shader)
	{
		//	コンピュートシェーダー読み込み
		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_init_cs.cso", init_shader.GetAddressOf());
		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_emit_cs.cso", emit_shader.GetAddressOf());
		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_update_cs.cso", update_shader.GetAddressOf());
		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_begin_frame_cs.cso", begin_frame_shader.GetAddressOf());
		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_end_frame_cs.cso", end_frame_shader.GetAddressOf());

		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_bitonic_sort_b2_cs.cso", sort_b2_shader.GetAddressOf());
		GpuResourceUtils::LoadComputShader(device, "Data/Shader/compute_particle_bitonic_sort_c2_cs.cso", sort_c2_shader.GetAddressOf());

		//	描画用情報生成
		GpuResourceUtils::LoadVertexShader(device, "Data/Shader/compute_particle_render_vs.cso", nullptr, 0, 0, vertex_shader.GetAddressOf());
		GpuResourceUtils::LoadGeometryShader(device, "Data/Shader/compute_particle_render_gs.cso", geometry_shader.GetAddressOf());
		GpuResourceUtils::LoadPixelShader(device, "Data/Shader/compute_particle_render_ps.cso", pixel_shader.GetAddressOf());

		GpuResourceUtils::LoadVertexShader(device, "Data/Shader/compute_particle_trail_vs.cso", nullptr, 0, 0, trail_vertex_shader.GetAddressOf());
		GpuResourceUtils::LoadPixelShader(device, "Data/Shader/compute_particle_trail_ps.cso", trail_pixel_shader.GetAddressOf());
	}

	this->shader_resource_view = shader_resource_view;
}

compute_particle_system::~compute_particle_system()
{
}

void compute_particle_system::emit(const emit_particle_data& data)
{
	if (emit_particles.size() >= num_emit_particles)
	{
		return;
	}

	aliveUntil = (std::max)(aliveUntil, systemTime + data.parameter.y); // parameter.yは寿命

	emit_particles.emplace_back(data);
}

void compute_particle_system::update(ID3D11DeviceContext* immediate_context, DirectX::XMFLOAT3 parent_delta, float elapsed_time)
{
	// システムの時間を進める
	systemTime += elapsed_time;

	// 出す予定の粒がなくて、全部の粒の寿命が過ぎていたら何もしない
	if (emit_particles.empty() && systemTime > aliveUntil && one_shot_initialize)
	{
		return;
	}

	//	定数バッファ設定
	{
		immediate_context->CSSetConstantBuffers(10, 1, common_constant_buffer.GetAddressOf());
		immediate_context->CSSetConstantBuffers(11, 1, bitonic_sort_constant_buffer.GetAddressOf());

		// 点の数が変わったら、生きている粒を全部消す（履歴の並びがずれるため）
		if (trail_points_dirty)
		{
			clear(immediate_context);
			trail_points_dirty = false;
		}

		//	定数バッファ更新
		common_constants constant{};
		constant.elapsed_time = elapsed_time;
		constant.texture_split_count = texture_split_count;
		constant.system_num_particles = num_particles;
		constant.total_emit_count = static_cast<UINT>(emit_particles.size());
		constant.parent_delta = parent_delta;
		constant.parent_world = parent_world;
		constant.local_space = local_space;
		constant.dissolve_mode = dissolve_mode;
		constant.dissolve_softness = dissolve_softness;

		// トレイルのヘッドを一定間隔で進める
		trail_timer += elapsed_time;
		while (trail_interval > 0.0f && trail_timer >= trail_interval)
		{
			trail_timer -= trail_interval;
			trail_head = (trail_head + 1) % trail_point_count;
		}
		noise_time += elapsed_time;

		constant.trail_head = trail_head;
		constant.trail_points = trail_point_count;
		constant.trail_width = trail_width;
		constant.trail_enable = trail_enable ? 1 : 0;
		constant.trail_align = trail_align;
		constant.force_vortex = force_vortex;
		constant.force_attract = force_attract;
		constant.force_noise = force_noise;
		constant.force_noise.z = noise_time; // zは時間として使う
		constant.soft_distance = softDistance;

		immediate_context->UpdateSubresource(common_constant_buffer.Get(), 0, nullptr, &constant, 0, 0);
	}


	//	SRV/UAV設定
	{
		//	
		immediate_context->CSSetShaderResources(0, 1, particle_emit_shader_resource_view.GetAddressOf());

		//	Append/Consumeバッファ初期化処理
		if (!one_shot_initialize)
		{
			UINT clear_parameter = 0;
			immediate_context->CSSetUnorderedAccessViews(0, 1, particle_append_consume_unordered_access_view.GetAddressOf(), &clear_parameter);
		}

		ID3D11UnorderedAccessView* uavs[] =
		{
			particle_data_unordered_access_view.Get(),
			particle_append_consume_unordered_access_view.Get(),
			indirect_data_unordered_access_view.Get(),
			particle_header_unordered_access_view.Get(),
			trail_history_uav.Get()
		};
		immediate_context->CSSetUnorderedAccessViews(0, ARRAYSIZE(uavs), uavs, nullptr);
	}

	//	初期化処理
	if (!one_shot_initialize)
	{
		one_shot_initialize = true;
		immediate_context->CSSetShader(init_shader.Get(), nullptr, 0);
		immediate_context->Dispatch(num_particles / NumParticleThread, 1, 1);
	}

	//	フレーム開始時の処理
	{
		//	現在フレームでのパーティクル総数を算出
		//	それに合わせて各種設定を行う
		immediate_context->CSSetShader(begin_frame_shader.Get(), nullptr, 0);
		immediate_context->Dispatch(1, 1, 1);
	}

	//	エミット処理
	if (!emit_particles.empty())
	{
		//	エミットバッファ更新
		D3D11_BOX write_box = {};
		write_box.left = 0;
		write_box.right = static_cast<UINT>(emit_particles.size() * sizeof(emit_particle_data));
		write_box.top = 0;
		write_box.bottom = 1;
		write_box.front = 0;
		write_box.back = 1;
		immediate_context->UpdateSubresource(particle_emit_buffer.Get(),
			0,
			&write_box,
			emit_particles.data(),
			static_cast<UINT>(emit_particles.size() * sizeof(emit_particle_data)),
			0);
		immediate_context->CSSetShader(emit_shader.Get(), nullptr, 0);
		//immediate_context->Dispatch(static_cast<UINT>(emit_particles.size()), 1, 1);
		immediate_context->DispatchIndirect(indirect_data_buffer.Get(), EmitDispatchIndirectOffset);
		emit_particles.clear();
	}

	//	更新処理
	{
		immediate_context->CSSetShader(update_shader.Get(), nullptr, 0);
		//immediate_context->Dispatch(num_particles / NumParticleThread, 1, 1);
		immediate_context->DispatchIndirect(indirect_data_buffer.Get(), UpdateDispatchIndirectOffset);
	}

	//	バイトニックソート
	{
		ID3D11ComputeShader* current = nullptr;
		for (const SortStep& step : sortSteps)
		{
			ID3D11ComputeShader* shader = step.useC2 ? sort_c2_shader.Get() : sort_b2_shader.Get();
			if (shader != current) // 同じシェーダーなら設定し直さない
			{
				immediate_context->CSSetShader(shader, nullptr, 0);
				current = shader;
			}
			immediate_context->CSSetConstantBuffers(11, 1, step.constantbuffer.GetAddressOf()); // 差し替えるだけ
			immediate_context->Dispatch(step.groups, 1, 1);
		}
	}


	//	フレーム終了時の処理
	{
		//	総パーティクル数を変動させる
		immediate_context->CSSetShader(end_frame_shader.Get(), nullptr, 0);
		immediate_context->Dispatch(1, 1, 1);
	}

	//	UAV設定
	{
		ID3D11UnorderedAccessView* uavs[] = { nullptr, nullptr, nullptr, nullptr, nullptr, };
		immediate_context->CSSetUnorderedAccessViews(0, ARRAYSIZE(uavs), uavs, nullptr);
	}
}

void compute_particle_system::render(ID3D11DeviceContext* immediate_context)
{
	// 出す予定の粒がなくて、全部の粒の寿命が過ぎていたら何もしない
	if (emit_particles.empty() && systemTime > aliveUntil && one_shot_initialize)
	{
		return;
	}

	//	点描画設定
	immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);

	//	シェーダー設定
	immediate_context->VSSetShader(vertex_shader.Get(), nullptr, 0);
	immediate_context->GSSetShader(geometry_shader.Get(), nullptr, 0);
	immediate_context->PSSetShader(pixel_shader.Get(), nullptr, 0);

	//	入力レイアウト設定
	immediate_context->IASetInputLayout(nullptr);

	//	リソース設定
	immediate_context->PSSetShaderResources(0, 1, shader_resource_view.GetAddressOf());
	immediate_context->GSSetShaderResources(0, 1, particle_data_shader_resource_view.GetAddressOf());
	immediate_context->GSSetShaderResources(1, 1, particle_header_shader_resource_view.GetAddressOf());

	immediate_context->GSSetConstantBuffers(10, 1, common_constant_buffer.GetAddressOf());
	immediate_context->PSSetConstantBuffers(10, 1, common_constant_buffer.GetAddressOf());

	//	バッファクリア
	ID3D11Buffer* clear_buffer[] = { nullptr };
	UINT strides[] = { 0 };
	UINT offsets[] = { 0 };
	immediate_context->IASetVertexBuffers(0, 1, clear_buffer, strides, offsets);
	immediate_context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);

	//	GPU側で計算したパーティクルの描画数をCPU側で取得して描画コールを呼び出すのはもったいないので、
	//	DrawIndirect命令を使ってGPU側だけで処理させる
	immediate_context->DrawInstancedIndirect(indirect_data_buffer.Get(), DrawIndirectOffset);

	//	シェーダ無効化
	immediate_context->VSSetShader(nullptr, nullptr, 0);
	immediate_context->GSSetShader(nullptr, nullptr, 0);
	immediate_context->PSSetShader(nullptr, nullptr, 0);

	//	リソースクリア
	ID3D11ShaderResourceView* clear_shader_resource_views[] = { nullptr, nullptr };
	immediate_context->PSSetShaderResources(0, 1, clear_shader_resource_views);
	immediate_context->GSSetShaderResources(0, 2, clear_shader_resource_views);
}

// トレイルを描く関数
void compute_particle_system::render_trail(ID3D11DeviceContext* immediate_context)
{
	if (!trail_enable) return;

	// 帯は三角形ストリップ。インスタンスごとに切れるので、粒同士は繋がらない
	immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	immediate_context->IASetInputLayout(nullptr);

	ID3D11Buffer* clear_buffer[] = { nullptr };
	UINT strides[] = { 0 };
	UINT offsets[] = { 0 };
	immediate_context->IASetVertexBuffers(0, 1, clear_buffer, strides, offsets);
	immediate_context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);

	immediate_context->VSSetShader(trail_vertex_shader.Get(), nullptr, 0);
	immediate_context->GSSetShader(nullptr, nullptr, 0);
	immediate_context->PSSetShader(trail_pixel_shader.Get(), nullptr, 0);

	ID3D11ShaderResourceView* srvs[] =
	{
		particle_data_shader_resource_view.Get(),   // t0
		particle_header_shader_resource_view.Get(), // t1
		trail_history_srv.Get(),					// t2
	};
	immediate_context->VSSetShaderResources(0, ARRAYSIZE(srvs), srvs);
	immediate_context->VSSetConstantBuffers(10, 1, common_constant_buffer.GetAddressOf());
	immediate_context->PSSetConstantBuffers(10, 1, common_constant_buffer.GetAddressOf());

	// 頂点数 = 点の数×2(左右)、インスタンス数 = 粒の最大数
	immediate_context->DrawInstanced(trail_point_count * 2, num_particles, 0, 0);

	// 後片付け
	ID3D11ShaderResourceView* null_srvs[] = { nullptr, nullptr, nullptr };
	immediate_context->VSSetShaderResources(0, ARRAYSIZE(null_srvs), null_srvs);
	immediate_context->VSSetShader(nullptr, nullptr, 0);
	immediate_context->PSSetShader(nullptr, nullptr, 0);
}

void compute_particle_system::clear(ID3D11DeviceContext* immediate_context)
{
	aliveUntil = systemTime;

	// CPU側の生成町キューを空にする
	emit_particles.clear();

	// Append/Consumeバッファのカウンタを0にリセット
	UINT clear_parameter = 0;
	immediate_context->CSSetUnorderedAccessViews(0, 1, particle_append_consume_unordered_access_view.GetAddressOf(), &clear_parameter);

	ID3D11UnorderedAccessView* uavs[] =
	{
		particle_data_unordered_access_view.Get(),
		particle_append_consume_unordered_access_view.Get(),
		indirect_data_unordered_access_view.Get(),
		particle_header_unordered_access_view.Get()
	};
	immediate_context->CSSetUnorderedAccessViews(0, ARRAYSIZE(uavs), uavs, nullptr);

	// 全パーティクルを初期状態にするシェーダーを実行する
	immediate_context->CSSetShader(init_shader.Get(), nullptr, 0);
	immediate_context->Dispatch(num_particles / NumParticleThread, 1, 1);

	// UAVのアンバインド
	ID3D11UnorderedAccessView* null_uavs[] = { nullptr, nullptr, nullptr, nullptr };
	immediate_context->CSSetUnorderedAccessViews(0, ARRAYSIZE(null_uavs), null_uavs, nullptr);

	// GPU状の「生存パーティクル数」を強制的に0にする
	UINT zeros[3] = { 0, 0, 0 };
	D3D11_BOX box = {};
	box.right = sizeof(zeros);
	box.bottom = 1;
	box.back = 1;
	immediate_context->UpdateSubresource(indirect_data_buffer.Get(), 0, &box, zeros, 0, 0);
}
