#include "DebugCamera.h"

#include <imgui.h>
#include <windows.h>
#include <algorithm>

// カメラからコントローラーへパラメータを同期する
void DebugCamera::SyncCameraToController(const Camera& camera)
{
	eye = camera.GetEye();
	focus = camera.GetFocus();
	up = camera.GetUp();
	right = camera.GetRight();

	// 視点から注視点までの距離を算出
	DirectX::XMVECTOR Eye = DirectX::XMLoadFloat3(&eye);
	DirectX::XMVECTOR Focus = DirectX::XMLoadFloat3(&focus);
	DirectX::XMVECTOR Vec = DirectX::XMVectorSubtract(Focus, Eye);
	DirectX::XMVECTOR Distance = DirectX::XMVector3Length(Vec);
	DirectX::XMStoreFloat(&distance, Distance);

	// 回転角度を算出
	const DirectX::XMFLOAT3& front = camera.GetFront();
	angleX = ::asinf(-front.y);
	if (up.y < 0)
	{
		if (front.y > 0)
		{
			angleX = -DirectX::XM_PI - angleX;
		}
		else
		{
			angleX = DirectX::XM_PI - angleX;
		}
		angleY = ::atan2f(front.x, front.z);
	}
	else
	{
		angleY = ::atan2f(-front.x, -front.z);
	}

}

// コントローラーからカメラへパラメータを同期する
void DebugCamera::SyncControllerToCamera(Camera& camera)
{
	camera.SetLookAt(eye, focus, up);
}

// 更新処理
void DebugCamera::Update()
{
	// デバッグウインドウ操作中は処理しない
	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow))
	{
		return;
	}

	// IMGUIのマウス入力値を使ってカメラ操作する
	ImGuiIO io = ImGui::GetIO();

	// マウスカーソルの移動量を求める
	float moveX = io.MouseDelta.x * 0.02f;
	float moveY = io.MouseDelta.y * 0.02f;

	// キー入力
	bool pressMoveKey =
		   GetKeyState('W') < 0
		|| GetKeyState('A') < 0
		|| GetKeyState('S') < 0
		|| GetKeyState('D') < 0;

	bool pressAngleKey =
		   GetKeyState('I') < 0
		|| GetKeyState('J') < 0
		|| GetKeyState('K') < 0
		|| GetKeyState('L') < 0;

	// マウス右ボタン押下中
	if (io.MouseDown[ImGuiMouseButton_Right])
	{
		// Y軸回転
		angleY += moveX * 0.5f;
		if (angleY > DirectX::XM_PI)
		{
			angleY -= DirectX::XM_2PI;
		}
		else if (angleY < -DirectX::XM_PI)
		{
			angleY += DirectX::XM_2PI;
		}
		// X軸回転
		angleX += moveY * 0.5f;
		if (angleX > DirectX::XM_PI)
		{
			angleX -= DirectX::XM_2PI;
		}
		else if (angleX < -DirectX::XM_PI)
		{
			angleX += DirectX::XM_2PI;
		}
	}
	// マウス中ボタン押下中
	else if (io.MouseDown[ImGuiMouseButton_Middle])
	{
		// 平行移動
		float s = distance * 0.035f;
		float x = moveX * s;
		float y = moveY * s;

		eye.x -= right.x * x;
		eye.y -= right.y * x;
		eye.z -= right.z * x;

		eye.x += up.x * y;
		eye.y += up.y * y;
		eye.z += up.z * y;
	}

	// マウスホイール
	if ((io.MouseWheel != 0) && (io.MouseDown[ImGuiMouseButton_Right]))
	{
		// 移動速度の変更
		moveSpeed += io.MouseWheel * moveSpeed * 0.1f;
		moveSpeed = std::clamp(moveSpeed, 0.1f, 100.0f);
	}

	float sx = ::sinf(angleX);
	float cx = ::cosf(angleX);
	float sy = ::sinf(angleY);
	float cy = ::cosf(angleY);

	// カメラの方向を算出
	DirectX::XMVECTOR Front = DirectX::XMVectorSet(-cx * sy, -sx, -cx * cy, 0.0f);
	DirectX::XMVECTOR Right = DirectX::XMVectorSet(cy, 0, -sy, 0.0f);
	DirectX::XMVECTOR Up = DirectX::XMVector3Cross(Right, Front);

	if ((io.MouseDown[ImGuiMouseButton_Right] && pressMoveKey) || (GetAsyncKeyState(VK_SHIFT) && pressMoveKey))
	{
		float speed = moveSpeed * io.DeltaTime;

		DirectX::XMFLOAT3 front;
		DirectX::XMStoreFloat3(&front, Front);

		if (GetKeyState('W') < 0)
		{
			eye.x += front.x * speed;
			eye.y += front.y * speed;
			eye.z += front.z * speed;
		}
		if (GetKeyState('A') < 0)
		{
			eye.x -= right.x * speed;
			eye.y -= right.y * speed;
			eye.z -= right.z * speed;
		}
		if (GetKeyState('S') < 0)
		{
			eye.x -= front.x * speed;
			eye.y -= front.y * speed;
			eye.z -= front.z * speed;
		}
		if (GetKeyState('D') < 0)
		{
			eye.x += right.x * speed;
			eye.y += right.y * speed;
			eye.z += right.z * speed;
		}
	}

	if (pressAngleKey)
	{
		float speed = turnSpeed * io.DeltaTime;
		// Y軸回転
		if (GetKeyState('I') < 0)
		{
			angleX -= speed;
		}
		if (GetKeyState('K') < 0)
		{
			angleX += speed;
		}
		if (GetKeyState('J') < 0)
		{
			angleY -= speed;
		}
		if (GetKeyState('L') < 0)
		{
			angleY += speed;
		}
	}

	// カメラの視点＆注視点を算出
	DirectX::XMVECTOR Eye = DirectX::XMLoadFloat3(&eye);
	DirectX::XMVECTOR Distance = DirectX::XMVectorSet(distance, distance, distance, 0.0f);
	DirectX::XMVECTOR Focus = DirectX::XMVectorAdd(Eye, DirectX::XMVectorMultiply(Front, Distance));
	
	// ビュー行列からワールド行列を算出
	DirectX::XMMATRIX View = DirectX::XMMatrixLookAtLH(Eye, Focus, Up);
	DirectX::XMMATRIX World = DirectX::XMMatrixTranspose(View);
	
	// ワールド行列から方向を算出
	Right = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(1, 0, 0, 0), World);
	Up = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0, 1, 0, 0), World);
	
	// 結果を格納
	DirectX::XMStoreFloat3(&focus, Focus);
	DirectX::XMStoreFloat3(&up, Up);
	DirectX::XMStoreFloat3(&right, Right);
}