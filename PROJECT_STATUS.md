# 当前工作状态

## 当前实现

世界会话先校验商店货架、库存条目引用与当前金币，再提交买卖。旅店先检查余额，再一起提交恢复和费用。下一项为 C50。

## 当前阻断

定向验收无阻断。此前额外执行的 `event_domain` 在主线区域00事件042步骤018缺少场景人物1，见 `build/c09/verification-ctest.log`。

## 实际验证范围

- MinGW Release 构建并通过 `inventory_transaction`、`economy_integration`、`npc_conversation`、`armor_crafting`。
- 商人事件实测买入，商店输入实测高位槽出售、取消和确认时的余额不足、满包、预留、余额上限及过期引用。拒绝前后比较金币、库存和人物状态。
- 通过 NPC 对话进入旅店，验证恰好支付、差一金币拒绝和取消，核对完整库存和人物状态。复用上一项资源和源夹具，未运行完整自然路线及发布打包。

## 当前指纹

- 资源输入身份 `d4d97369572ee6fa49972b439c8eb39f0ad77dd8113ee274dbe396c9dacfd0e8`
- 资源内容身份 `bb4c4ba4d78204a061c5d0c8e2d9fa5a1c1e3f4391271f54ebe59f0539e59f16`
- 资源清单 SHA256 `3ba8af1958ca8c667c862b35ddee771498340135778ee31e02f3cd86bde850de`
- `src/world/session.cpp` SHA256 `2a4e5d07ff8fb11b7336740388f67c22244b996907d444c6b1bef8be812b36ff`
- `src/inventory/inventory.cpp` SHA256 `a24d0ec804470c1caabbeb326bdce733c0ce815df89c22ec259e2255c2d1c8f3`
- `src/ui/shop.cpp` SHA256 `a7bea2d32b0ca224224a6e0000466ebba2fcbf9561c44c5ded2bf3b41a7a58f2`
- `tests/inventory_transaction_tests.cpp` SHA256 `40443558e4e571956a38d82d3b0db76e348229dd19ceaa102fb110afdc393ede`
- `tests/npc_conversation_tests.cpp` SHA256 `041b3af017d509ce359d387186bed68445912ae1be660bc3dffcb009eaf4a2a9`
