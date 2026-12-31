# 素材来源与许可

## 人物棋子展品（Statue）

> Statue by Zsky [CC-BY] (https://creativecommons.org/licenses/by/3.0/) via Poly Pizza (https://poly.pizza/m/NZo0rzQExF)

本项目使用该模型作为场景中的人物棋子展品（`exhibit_piece`），并做了以下修改：缩放到桌面摆件尺寸、在 Blender 中添加底座、导出为 OBJ。原始模型页面：https://poly.pizza/m/NZo0rzQExF 。许可证：CC-BY 3.0。

## 羊皮纸纸张纹理（Paper005）

Paper005 texture from ambientCG (https://ambientcg.com/view?id=Paper005), licensed CC0. 本项目将其 Color 贴图转为 PPM 用作羊皮纸材质。

## 旧镜（Mirror）

Mirror by Isa Lousberg (CC0 / Public Domain) via Poly Pizza: https://poly.pizza/m/2WQIUVj5qr

本项目将其作为旧镜展品；原模型仅有一个材质，本项目把 OBJ 按对象拆成镜面与镜框/底座/支架两部分，镜面改为单色冷色材质，镜框/底座/支架改用生锈金属纹理，并缩放到柜顶尺寸。

## 镜框生锈金属纹理（Rusty Metal 03）

Rusty Metal 03 by Poly Haven (CC0): https://polyhaven.com/a/rusty_metal_03

本项目使用其 Diffuse 颜色贴图（从 4K 缩到 1K 转为 PPM），只贴在旧镜的镜框、底座和支架上，不贴在镜面上。

## 保险箱（Safe）

Safe by CreativeTrio (CC0 1.0 / Public Domain) via Poly Pizza: https://poly.pizza/m/N4egHD2Vms

本项目将其作为保险箱展品；在 Blender 中编辑并导出为 `assets/safe/safetybox.obj`，接入时统一缩放、居中并放到房间右下角（`safe`，位置 (13.0, 0, 7.0)，高 1.5）。

## 木纹（ambientCG）

以下纹理均来自 ambientCG，CC0：

- WoodFloor041: https://ambientcg.com/view?id=WoodFloor041 —— 主地板（floor），Color 贴图缩到 2K 并转为 PPM（`assets/wood/floor041_color.ppm`）。
- Wood029: https://ambientcg.com/view?id=Wood029 —— 桌面与木牌（table/plaque），Color 贴图缩到 1K 并转为 PPM（`assets/wood/wood029_color.ppm`）。
- Planks039: https://ambientcg.com/view?id=Planks039 —— 柜子与门（cabinet/door），Color 贴图缩到 1024×512（保持 2:1）并转为 PPM（`assets/wood/planks039_color.ppm`）。
- WoodFloor051: https://ambientcg.com/view?id=WoodFloor051 —— 已下载备用，暂未使用。

本项目只使用上述贴图的 Color 图（未接 Normal/Roughness/AO）。

## 墙面灰泥（ambientCG）

- PaintedPlaster010: https://ambientcg.com/view?id=PaintedPlaster010 —— room 墙面，Color 贴图缩到 1K 并转为 PPM（`assets/plaster/paintedplaster010_color.ppm`）。
- PaintedPlaster015: https://ambientcg.com/view?id=PaintedPlaster015 —— 独立 ceiling 天花板，Color 贴图缩到 1K 并转为 PPM（`assets/plaster/paintedplaster015_color.ppm`）。

## 门帘布料（ambientCG Fabric079）

Fabric079 texture from ambientCG (https://ambientcg.com/view?id=Fabric079), licensed CC0. 本项目只使用 Color 贴图，从 2K PNG 缩到 1024×1024 并转为 PPM（`assets/fabric/fabric079_color.ppm`），供门帘自由曲面后续接入使用；Normal/Roughness 未接入。

## 保险箱金属漆面（ambientCG CorrugatedSteel007B）

CorrugatedSteel007B texture from ambientCG (https://ambientcg.com/view?id=CorrugatedSteel007B), licensed CC0. 本项目只使用 Color 贴图，从 2K PNG 缩到 1024×1024 并转为 PPM（`assets/metal/corrugatedsteel007b_color.ppm`）。Normal / Displacement / Roughness / AO 未接入；Color 图里的竖向锈迹保留，但集装箱式压棱不会出现。
