.section .rdata,"dr"
.globl p_wrap_start
p_wrap_start:
.incbin "payload/wrap_d3d11.dll"
.globl p_wrap_end
p_wrap_end:
.globl p_dxvk11_start
p_dxvk11_start:
.incbin "payload/dxvk_d3d11.dll"
.globl p_dxvk11_end
p_dxvk11_end:
.globl p_dxvkdxgi_start
p_dxvkdxgi_start:
.incbin "payload/dxvk_dxgi.dll"
.globl p_dxvkdxgi_end
p_dxvkdxgi_end:
.globl p_core_start
p_core_start:
.incbin "payload/core_1.618.5.dll"
.globl p_core_end
p_core_end:
.globl p_w11_start
p_w11_start:
.incbin "payload/wine_d3d11.dll"
.globl p_w11_end
p_w11_end:
.globl p_wdxgi_start
p_wdxgi_start:
.incbin "payload/wine_dxgi.dll"
.globl p_wdxgi_end
p_wdxgi_end:
.globl p_w9_start
p_w9_start:
.incbin "payload/wine_d3d9.dll"
.globl p_w9_end
p_w9_end:
.globl p_w10_start
p_w10_start:
.incbin "payload/wine_d3d10.dll"
.globl p_w10_end
p_w10_end:
.globl p_w10_1_start
p_w10_1_start:
.incbin "payload/wine_d3d10_1.dll"
.globl p_w10_1_end
p_w10_1_end:
.globl p_w10core_start
p_w10core_start:
.incbin "payload/wine_d3d10core.dll"
.globl p_w10core_end
p_w10core_end:
.globl p_wwined3d_start
p_wwined3d_start:
.incbin "payload/wine_wined3d.dll"
.globl p_wwined3d_end
p_wwined3d_end:
.globl p_mgl32_start
p_mgl32_start:
.incbin "payload/mesa_opengl32.dll"
.globl p_mgl32_end
p_mgl32_end:
.globl p_mgallium_start
p_mgallium_start:
.incbin "payload/mesa_libgallium_wgl.dll"
.globl p_mgallium_end
p_mgallium_end:
