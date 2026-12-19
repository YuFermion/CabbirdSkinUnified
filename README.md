# Story Outfit Sync (剧情服装同步)

Cabbird v1.5.0 第三方插件，面向《蓝色星原：旅谣》(Azur Promilia / AP)。

## 功能简介

1. **主角剧情换装同步**：在剧情演出中，游戏原生为主角创建剧情模型时仅应用了发型、发色、瞳色等捏脸外观，而将服装保留为默认套装。插件会自动读取玩家当前装备的 `AvatarData`（商城/衣柜服装、自定义染色、袜子与丹尼尔设置、头部/胸部/背部配饰），安全同步到剧情主角的 `BiologyAvatar` / `AvatarController` 上，同时保留剧情动画轨（`Animator` / Timeline）、表情 BlendShape 与动态渲染元素。
2. **其他角色皮肤同步（v1.1.0 新增）**：自动读取 `HeroManager` 中玩家当前已穿戴非默认皮肤（`TDHeroClothing.unitId`）的伙伴角色，并通过 `AssetManager.HasAsset` 校验资源存在性后，在剧情流式加载（`StoryResUnit.Load`）、角色布局加载（`CharacterActor` / `DormProcessCharacterActor`）、路径解析（`StoryRuntimeHelper.GetRealHeroPath` / `StoryResManager.LoadRes`）以及大世界任务/对话角色加载（`NpcData.GetModePath`）时，仅将匹配到该角色默认模型的加载请求安全重定向为其已穿戴的皮肤模型。
3. **伙伴皮肤剧情骨骼修复与布料物理（v1.1.1 新增）**：通过加载期捕获皮肤原生骨骼静息姿态，并在 `MagicaCloth2.ClothManager.ClothUpdate` 前按哈希仅重置动态头发与布料骨骼，彻底隔离原皮剧情动画轨对异构皮肤发型骨骼的轴向扭曲，同时自动启用 `MagicaCloth2` 布料与头发物理模拟（支持全强度或原生权重切换），完整保留剧情面部表情与肢体动作。

### 核心特性

- **主角与伙伴双管线支持**：主角采用 `AvatarController.SetAvatarData` 动态换装（即时 Hook + 帧巡检兜底），伙伴角色采用加载期 Prefab 重定向并自动还原表资产与 `unitId`（避免污染缓存资产或影响剧情动画/语音索引）。
- **只替换默认外观，不覆盖剧情专属造型**：仅当剧情角色匹配某位已拥有角色的原皮 `unitId` / 默认模型路径且玩家当前装备了非默认皮肤时才触发替换，剧情特殊 NPC 与专属换装角色不受影响。
- **全流程覆盖与独立开关**：支持主线/支线剧情、家园宿舍剧情以及大世界任务/对话角色，并支持按需开关各项功能。
- **严格遵循公开 C ABI v1 SDK 规范**：动态 CRT (`/MD`)、线程域隔离、零跨帧托管裸指针、完整热重载安全清理。

## 安装方式

1. 在 GitHub Releases 下载最新版本的 `io.github.yufermion.skin-unified-x.y.z.zip`，或在 Cabbird 第三方插件源中添加本仓库的 `pluginmaster.json`。
2. 启用插件后，主角与已穿戴皮肤的其他角色在进入新剧情或任务对话时会自动显示当前穿戴的皮肤。

## 局限说明

- 预渲染视频（`StoryType.Video` / CG 影片）为静态视频文件，无法在运行时替换服装。
- 已加载进当前大世界视野内的 NPC 模型在本次加载期间不会原地重建，切图、重新进入视野或触发新剧情加载后生效。
- 若某段早期剧情将伙伴角色实例直接烘焙在场景层级中（而非流式/Prefab 动态加载），插件会主动跳过以避免破坏 Timeline 绑定。
- 主角仅支持同性别模型同步，若某段剧情强制使用了其他角色模型，插件会自动跳过以避免模型错乱。
