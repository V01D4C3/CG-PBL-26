# 素材 / 纹理索引

所有纹理只提交了 **Color 图转成的 PPM**（loader 内做 sRGB → 线性解码）；Normal / Roughness / AO / Displacement 未接入、未提交。
下载原 ZIP 留在 `FINALPBL/` 根目录但未跟踪，不提交。

## 木纹（ambientCG，CC0）

| 文件 | ambientCG ID | 原图 → 当前尺寸 | 用在 |
|---|---|---|---|
| `wood/floor041_color.ppm` | WoodFloor041 | 2K → 2048×2048 | `floor` 独立地板，`buildFloor()`，UV scale=ROOM_W |
| `wood/wood029_color.ppm` | Wood029 | 2K → 1024×1024 | `table`、`plaque` |
| `wood/planks039_color.ppm` | Planks039 | 2K → 1024×512（保持 2:1） | `cabinet`、`door`；门 `swapXFaceUV=true` 竖铺，scale=3.2 |
| （备用，未加载） | WoodFloor051 | 未转 PPM | 备用 |

## 灰泥（ambientCG，CC0）

| 文件 | ambientCG ID | 原图 → 当前尺寸 | 用在 |
|---|---|---|---|
| `plaster/paintedplaster010_color.ppm` | PaintedPlaster010 | 2K → 1024×1024 | `room` 四面墙 |
| `plaster/paintedplaster015_color.ppm` | PaintedPlaster015 | 2K → 1024×1024 | 独立 `ceiling` 天花板 |

## 其他已用纹理

| 文件 | 来源 | 用在 |
|---|---|---|
| `parchment.ppm`（源图 `parchment/Paper005_Color.png`） | ambientCG Paper005，CC0 | `parchment` |
| `mirror/rusty_metal_03_diff.ppm` | Poly Haven rusty_metal_03，CC0 | `mirror_frame` |

## 改法（摘要）

- 换图：替换对应 PPM，路径在 `code/main.cpp` 的 `initCabinScene()` 里 `loadTextureAt(...)`。
- UV：`assignBoxUVs(mesh, scale, swapXFaceUV, texAspect)`，scale 越大纹理越稀。
- tint：对应 builder 里 `addBoxFaces(..., r,g,b)` / `room` 的 `wallC/ceilC`。
- 许可：`../CREDITS.md`；原始 ZIP 不提交。
