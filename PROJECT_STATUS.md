# 当前工作状态

## 当前实现

商人事件通过商店 ID 读取 Content 共享的有序货架。购买、界面与路线工具使用同一货架和统一目录价格。下一项为 C49。

## 当前阻断

定向验收无阻断。此前额外执行的 `event_domain` 在主线区域00事件042步骤018缺少场景人物1，见 `build/c09/verification-ctest.log`。

## 实际验证范围

- MinGW Release 构建 `inventory_transaction_tests`、`npc_conversation_tests`、`tunshi_route`。资源编译生成 4614 项资源，当前源夹具生成通过。
- 库存事务与 NPC 会话检查通过。构造的 NPC 服务打开新货架，核对顺序，渲染第二项并完成购买。源夹具 Python 4 项通过，包含坏货架和坏商品引用。
- 对照 4348fe3 记录的原版目录基准，核对全部 18 张货架各项顺序和 353 项基础价格。楼桑村短路线从新游戏走正常导航、对话和购买，1816 帧通过。未逐店购买、运行完整自然路线或发布打包。

## 当前指纹

- 资源输入身份 `d4d97369572ee6fa49972b439c8eb39f0ad77dd8113ee274dbe396c9dacfd0e8`
- 资源内容身份 `bb4c4ba4d78204a061c5d0c8e2d9fa5a1c1e3f4391271f54ebe59f0539e59f16`
- 资源清单 SHA256 `3ba8af1958ca8c667c862b35ddee771498340135778ee31e02f3cd86bde850de`
- `tools/event_resources.py` 提交内容 SHA256 `5443d85cbd2cfc5ae2c681c676af00c9011a26410b39ab5fab1468d3eee75c62`
- `src/inventory/economy.cpp` 提交内容 SHA256 `3226cce3e3215c82b7a1d9be9a3297a3f9ab0f573100ccc9e2a44e2cd92cdffc`
- `src/ui/field_interaction.cpp` 提交内容 SHA256 `ec67ebb9e2d8d205f4913caf3e43334c76df837658c29bcfcdebcfef3f2f41d3`
- `src/app/route.cpp` 提交内容 SHA256 `bed054385a92d58113353bc4e1336512c76aa413295ae90734bacc142f3b2bcc`
