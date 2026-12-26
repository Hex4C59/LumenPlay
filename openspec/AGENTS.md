# AGENTS.md (`openspec/`)

本目录管理 LumenPlay 的现行规格、变更提案和历史记录。

## 目录与文件说明

| 名称 | 类型 | 作用说明 |
| :--- | :--- | :--- |
| `AGENTS.md` | 文件 | 目录索引与维护约定 |
| `config.yaml` | 文件 | 项目级 OpenSpec 配置、中文文档规则及实施和归档指引 |
| [changes/](changes/AGENTS.md) | 目录 | 活动变更与历史归档；未验收的增量不视为现行规格 |
| [specs/](specs/AGENTS.md) | 目录 | 按能力组织的现行规格，包含已验收的本地播放回归 |

## 模块约束

- 在仓库根目录执行 OpenSpec CLI 时使用 `.\.agents\node_modules\.bin\openspec.cmd`。
- 结构校验不替代构建、运行验证或开发者验收。新建和归档变更时同步维护本目录及子目录的 `AGENTS.md`。
