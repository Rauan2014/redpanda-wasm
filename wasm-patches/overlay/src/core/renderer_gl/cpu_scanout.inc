// libctru's PrintConsole writes RGB565 pixels directly into a linear LCD
// framebuffer. No PICA draw or display transfer populates colourBufferCache.
bool RendererGL::bindCpuScanout(unsigned screen, u32 address, u32 config, u32 stride) {
	constexpr u32 height = 240;
	constexpr u32 rowBytes = height * sizeof(u16);
	const u32 width = screen == 0 ? 400 : 320;
	if (!address || (config & 7) != 2 || stride < rowBytes) return false;

	const u64 bytes = u64(width - 1) * stride + rowBytes;
	if (u64(address) + bytes > UINT32_MAX) return false;
	const u8* source = gpu.getPointerPhys<u8>(address, static_cast<u32>(bytes));
	if (!source) return false;

	// For linear lower LCDs the browser can present the CPU pixels directly.
	// Avoid a WebGL upload followed by a synchronous canvas readback.
	if (screen == 1 && EM_ASM_INT({
		return window.__pandaBottom565 && window.__pandaBottom565(HEAPU8, $0, $1) ? 1 : 0;
	}, source, stride)) return false;

	auto& texture = cpuScanoutTextures[screen];
	auto& pixels = cpuScanoutPixels[screen];
	bool changed = !texture;
	// The cached binding helper need not switch active units when the
	// texture is already bound. Uploads, unlike draws, use the active unit.
	if (activeTexUnit != 0) {
		glActiveTexture(GL_TEXTURE0);
		activeTexUnit = 0;
	}
	if (!texture) {
		glGenTextures(1, &texture);
		bindTextureUnit(0, texture);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGB565, height, width);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		pixels.resize(width * height);
	} else {
		bindTextureUnit(0, texture);
	}

	// LCD columns are stored bottom-to-top. The display shader already
	// rotates the texture; reverse its rows to match cached GL surfaces.
	for (u32 x = 0; x < width; ++x) {
		auto* dst = pixels.data() + (width - 1 - x) * height;
		const auto* src = source + x * stride;
		if (std::memcmp(dst, src, rowBytes) != 0) {
			std::memcpy(dst, src, rowBytes);
			changed = true;
		}
	}
	if (changed) {
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, height, width, GL_RGB,
		                GL_UNSIGNED_SHORT_5_6_5, pixels.data());
	}
	return true;
}
