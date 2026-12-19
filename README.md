# Story Outfit Sync (剧情服装同步)

Cabbird v1.5.0 第三方插件，面向《蓝色星原：旅谣》(Azur Promilia / AP)。

## 功能简介

在剧情演出中，游戏原生为主角创建剧情模型时仅应用了发型、发色、瞳色等捏脸外观，而将服装保留为默认套装。本插件会自动读取玩家当前装备的 `AvatarData`（商城/衣柜服装、自定义染色、袜子与丹尼尔设置、头部/胸部/背部配饰），并将其安全同步到剧情主角的 `BiologyAvatar` / `AvatarController` 上，同时保留剧情动画轨（`Animator` / Timeline）、表情 BlendShape 与动态渲染元素。

### 核心特性

- **即时触发 + 帧巡检兜底**：可选挂钩 `StoryController.TryCreateMainPlayer` / `SetMainPlayer`，在剧情黑幕加载阶段即刻完成换装，减少首帧闪屏；若 Hook 不可用自动回退到帧巡检。
- **全流程覆盖**：支持主线/支线剧情（`StoryController`、`CharacterActor`、`BPlus` 演出）与家园宿舍剧情（`DormProcessManager`）。
- **细粒度控制**：支持按需开关配饰、袜子质感、武器外观与家园剧情，并支持在剧情播放中途一键关闭并还原默认服装，或点击按钮立即重新应用。
- **严格遵循公开 C ABI v1 SDK 规范**：动态 CRT (`/MD`)、线程域隔离、零跨帧托管裸指针、完整热重载安全清理。

## 安装方式

1. 在 GitHub Releases 下载最新版本的 `io.github.yufermion.skin-unified-x.y.z.zip`，或在 Cabbird 第三方插件源中添加本仓库的 `pluginmaster.json`。
2. 启用插件后，在剧情演出时会自动将主角默认衣服替换为当前身上穿戴的衣服。

## 局限说明

- 预渲染视频（`StoryType.Video` / CG 影片）为静态视频文件，无法在运行时替换服装。
- 仅支持同性别主角模型同步，若某段剧情强制使用了其他角色模型，插件会自动跳过以避免模型错乱。
