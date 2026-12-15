# LongCapture

<p align="center">
  <img src="./Doc/banner.png" width="360">
</p>

一款小巧、零依赖的长截图工具。

## 特性

- 仅一个 exe 文件，体积小（445KB），零依赖
- 支持窗口高亮，支持框选任意区域
- 支持多屏幕，支持高分屏

## 使用

- 确定截图区域后，在截图区域内滚动鼠标滚轮，就开始拼接长图
- 默认截图区域右侧可实时预览长图，右侧空间不足时自动切到左侧
- 工具条三个按钮：保存、复制到剪贴板、取消截图

## 限制

- 最低支持 Windows 10 1703（build 15063），x64，不支持 Mac 和 Linux
- 最大拼接高度 36000 像素（可通过 `--limit=N` 调整，负数取消限制）

## 命令

| 参数               | 说明                                                                                   |
| ------------------ | -------------------------------------------------------------------------------------- |
| `--region=x,y,w,h` | 预设选区（物理像素，`x,y` 为左上角，`w,h` 为宽高；多屏允许负数），跳过框选直接等待滚动 |
| `--output=PATH`    | 保存时直接写入该路径，不再弹保存对话框；父目录不存在会自动创建                         |
| `--limit=N`        | 最大拼接高度（物理像素），默认 36000；N 为负数表示不限制                               |

| 退出码 | 含义           |
| ------ | -------------- |
| `0`    | 正常退出       |
| `1`    | 命令行参数错误 |

- `--region` 启动时直接定稿选区（无框选、无窗口高亮），进入滚动等待；选区超出屏幕的部分会被裁掉。
- `--output` 仍由用户点击保存按钮触发写入，不会自动结束截图；复制/取消按钮行为不变。
- 不带参数启动仍是交互模式：框选、滚动、工具条收尾。

**示例**

```bat
LongCapture.exe --region=0,0,1920,1080

LongCapture.exe --region=0,0,1920,1080 --output=C:\Captures\page.png --limit=-1
```

## 赞助

<table>
  <tr>
    <td align="center">
      <img alt="支付宝赞助" src="./Doc/alipay.jpg" width="160" height="160">
      <p>支付宝赞助</p>
    </td>
    <td align="center">
      <img alt="微信赞助" src="./Doc/wechat.png" width="160" height="160">
      <p>微信赞助</p>
    </td>
    <td align="center">
      <img alt="作者微信" src="./Doc/author.jpg" width="160" height="160">
      <p>作者微信</p>
    </td>
    <td align="center">
      <img alt="公众号二维码" src="./Doc/gongzhonghao.jpg" width="160" height="160">
      <p>公众号：桌面软件</p>
    </td>
  </tr>
</table>
