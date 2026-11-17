# Vulkan probe

Output of `VulkanProbeTests` (T0.11) on 2026-11-17: MoltenVK 1.4.2, Vulkan loader 1.4.363, macOS 27.2.1.

```text
device            Apple M4 Pro
api version       1.2.357
driver version    0x000028a2
max image 2D      16384
max anisotropy    16.0
samplerAnisotropy 1
fillModeNonSolid  1
depthClamp        1
textureCompressionBC 1
triangleFans      1
pointPolygons     0
separateStencilMaskRef 1
imageViewFormatSwizzle 1
device extensions 130
```

`pointPolygons` is 0: point-mode polygon fill is unavailable, so the renderer must not use `VK_POLYGON_MODE_POINT`.
