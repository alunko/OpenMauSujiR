@AGENTS.md

# Claude Code だけの補足

- `.claude/rules/` は、対象のファイルを開くと自動で読み込まれる。`.claude/skills/` は、スキルとして呼び出せる。どちらも `.agents/` へのシンボリックリンクなので、直すときは `.agents/` のファイルを開く。
- 専用エージェントの定義は `.claude/agents/`。これはリンクではなく原本。
- 編集を禁止するファイルと、プッシュの前の確認は、`.claude/settings.json` で強制している。変えるときは `AGENTS.md` の表も直す。
