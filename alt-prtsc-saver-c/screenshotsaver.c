// screenshotsaver.c
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define ID_BTN_SAVE 101
#define ID_RADIO_PNG 201
#define ID_RADIO_JPG 202
#define ID_RADIO_BMP 203

uint8_t* GetClipboardBmp(size_t* outSize) {
	if (!outSize) return NULL;
	*outSize = 0;

	if (!IsClipboardFormatAvailable(CF_DIB)) {
		return NULL;
	}

	if (!OpenClipboard(NULL)) {
		return NULL;
	}

	HANDLE hData = GetClipboardData(CF_DIB);
	if (!hData) {
		CloseClipboard();
		return NULL;
	}

	SIZE_T dibSize = GlobalSize(hData);
	if (dibSize < sizeof(BITMAPINFOHEADER) || dibSize >(SIZE_T)(UINT32_MAX - sizeof(BITMAPINFOHEADER))) {
		CloseClipboard();
		return NULL;
	}

	const uint8_t* pDib = (const uint8_t*)GlobalLock(hData);
	if (!pDib) {
		CloseClipboard();
		return NULL;
	}

	const BITMAPINFOHEADER* bih = (const BITMAPINFOHEADER*)pDib;
	if (bih->biSize < sizeof(BITMAPINFOHEADER) || bih->biSize > dibSize) {
		GlobalUnlock(hData);
		CloseClipboard();
		return NULL;
	}

	DWORD headerSize = bih->biSize;
	DWORD colorTableSize = 0;

	if (bih->biBitCount <= 8) {
		DWORD colors = bih->biClrUsed ? bih->biClrUsed : (1U << bih->biBitCount);
		if (colors > (dibSize - headerSize) / sizeof(RGBQUAD)) {
			GlobalUnlock(hData);
			CloseClipboard();
			return NULL;
		}
		colorTableSize = colors * sizeof(RGBQUAD);
	}
	else if (bih->biCompression == BI_BITFIELDS && headerSize == sizeof(BITMAPINFOHEADER)) {
		if (dibSize - headerSize < 3 * sizeof(DWORD)) {
			GlobalUnlock(hData);
			CloseClipboard();
			return NULL;
		}
		colorTableSize = 3 * sizeof(DWORD);
	}

	size_t totalSize = sizeof(BITMAPFILEHEADER) + dibSize;
	uint8_t* bmpBuffer = (uint8_t*)malloc(totalSize);
	if (!bmpBuffer) {
		GlobalUnlock(hData);
		CloseClipboard();
		return NULL;
	}

	BITMAPFILEHEADER bfh = { 0 };
	bfh.bfType = 0x4D42;
	bfh.bfSize = (DWORD)totalSize;
	bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + headerSize + colorTableSize;

	memcpy(bmpBuffer, &bfh, sizeof(BITMAPFILEHEADER));
	memcpy(bmpBuffer + sizeof(BITMAPFILEHEADER), pDib, dibSize);

	GlobalUnlock(hData);
	CloseClipboard();

	*outSize = totalSize;
	return bmpBuffer;
}

enum OutputFormat {
	FORMAT_PNG = 1,
	FORMAT_JPG,
	FORMAT_BMP
};

enum OutputFormat g_outputFormat;

LRESULT CALLBACK WindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	switch (uMsg) {
	case WM_CTLCOLORSTATIC: {
		HDC hdc = (HDC)wParam;
		SetBkMode(hdc, TRANSPARENT);
		return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
	}
	case WM_CREATE: {
		HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(hWnd, GWLP_HINSTANCE);
		CreateWindowExW(0, L"BUTTON", L"Save", WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON, 270, 160, 80, 20,
			hWnd, (HMENU)ID_BTN_SAVE, hInst, NULL);
		CreateWindowExW(0, L"BUTTON", L"PNG", WS_VISIBLE | WS_CHILD | WS_GROUP | BS_AUTORADIOBUTTON, 20, 20, 120, 25,
			hWnd, (HMENU)ID_RADIO_PNG, hInst, NULL);
		CreateWindowExW(0, L"BUTTON", L"JPG", WS_VISIBLE | WS_CHILD | BS_AUTORADIOBUTTON, 20, 40, 120, 25,
			hWnd, (HMENU)ID_RADIO_JPG, hInst, NULL);
		HANDLE hButtonBmp = CreateWindowExW(0, L"BUTTON", L"BMP", WS_VISIBLE | WS_CHILD | BS_AUTORADIOBUTTON, 20, 60, 120, 25,
			hWnd, (HMENU)ID_RADIO_BMP, hInst, NULL);

		SendMessageW(hButtonBmp, BM_SETCHECK, BST_CHECKED, 0);
		g_outputFormat = FORMAT_BMP;
		break;
	}
	case WM_COMMAND: {
		if (HIWORD(wParam) == BN_CLICKED) {
			switch (LOWORD(wParam)) {
			case ID_BTN_SAVE: {
				size_t bmpSize = 0;
				uint8_t* bmpData = GetClipboardBmp(&bmpSize);

				if (!bmpData) {
					MessageBoxW(hWnd, L"Failed to read image from clipboard!", L"Error", MB_OK | MB_ICONERROR);
					break;
				}

				if (g_outputFormat == FORMAT_BMP) {
					HANDLE hFile = CreateFileW(L"output.bmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

					if (hFile == INVALID_HANDLE_VALUE) {
						MessageBoxW(hWnd, L"Failed to create image file!", L"Error", MB_OK | MB_ICONERROR);
						free(bmpData);
						break;
					}

					DWORD written = 0;
					WriteFile(hFile, bmpData, bmpSize, &written, NULL);
					CloseHandle(hFile);
				}
				else if (g_outputFormat == FORMAT_PNG) {
					int width, height, channels;
					uint8_t* pixels = stbi_load_from_memory(bmpData, bmpSize, &width, &height, &channels, 0);
					if (!pixels) {
						MessageBoxW(hWnd, L"Failed to load image!", L"Error", MB_OK | MB_ICONERROR);
						free(bmpData);
						break;
					}

					int success = stbi_write_png("output.png", width, height, channels, pixels, width * channels);

					stbi_image_free(pixels);

					if (!success) {
						MessageBoxW(hWnd, L"Failed to save image file!", L"Error", MB_OK | MB_ICONERROR);
					}
				}
				else if (g_outputFormat == FORMAT_JPG) {
					int width, height, channels;
					uint8_t* pixels = stbi_load_from_memory(bmpData, bmpSize, &width, &height, &channels, 3);
					if (!pixels) {
						MessageBoxW(hWnd, L"Failed to load image!", L"Error", MB_OK | MB_ICONERROR);
						free(bmpData);
						break;
					}

					int quality = 90;
					int success = stbi_write_jpg("output.jpg", width, height, 3, pixels, quality);

					stbi_image_free(pixels);

					if (!success) {
						MessageBoxW(hWnd, L"Failed to save image file!", L"Error", MB_OK | MB_ICONERROR);
					}
				}

				free(bmpData);
				break;
			}
			case ID_RADIO_PNG:
				g_outputFormat = FORMAT_PNG;
				break;
			case ID_RADIO_JPG:
				g_outputFormat = FORMAT_JPG;
				break;
			case ID_RADIO_BMP:
				g_outputFormat = FORMAT_BMP;
				break;
			}
		}
		break;
	}
	case WM_DESTROY: {
		PostQuitMessage(0);
		return 0;
	}
	}
	return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
	const wchar_t CLASS_NAME[] = L"AltPrtScSaver";

	WNDCLASSW wc = { 0 };
	wc.lpfnWndProc = WindowProc;
	wc.hInstance = hInstance;
	wc.lpszClassName = CLASS_NAME;
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

	RegisterClassW(&wc);

	HWND hWnd = CreateWindowExW(0, CLASS_NAME, L"Clipboard Screenshot Saver",
		WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 400, 250, NULL, NULL, hInstance, NULL);

	if (hWnd == NULL) return 0;

	ShowWindow(hWnd, nCmdShow);

	MSG msg = { 0 };
	while (GetMessageW(&msg, NULL, 0, 0) > 0) {
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	return (int)msg.wParam;
}