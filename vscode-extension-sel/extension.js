'use strict'

const vscode = require('vscode')
const path = require('node:path')
const fs = require('node:fs')
const { execFileSync } = require('node:child_process')

const PUSH_PATH = '/api/dsh-vscode-sel/push'
const PENDING_PATH = '/api/dsh-vscode-sel/pending'

let logChannel = null

function config() {
  return vscode.workspace.getConfiguration('dshSel')
}

function endpoint() {
  const raw = String(config().get('endpoint') || '').trim()
  const base = raw === '' ? 'http://127.0.0.1:3080' : raw
  return base.replace(/\/+$/, '')
}

function pathFor(document) {
  const fsPath = document.uri.fsPath
  const format = config().get('format')
  if (format === 'basename') return path.basename(fsPath)
  return path.resolve(fsPath)
}

function lineSuffix(selection) {
  if (config().get('includeLineNumbers') !== true) return ''
  const start = selection.start.line + 1
  const end = selection.end.line + 1
  if (end > start) return `:${start}-${end}`
  return `:${start}`
}

async function push(payload) {
  const url = endpoint() + PUSH_PATH
  const controller = new AbortController()
  const timer = setTimeout(() => controller.abort(), 5000)
  try {
    const response = await fetch(url, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify(payload),
      signal: controller.signal
    })
    if (!response.ok) {
      const text = await response.text().catch(() => '')
      throw new Error(`HTTP ${response.status}${text === '' ? '' : ': ' + text}`)
    }
    return await response.json().catch(() => ({}))
  } finally {
    clearTimeout(timer)
  }
}

function failureHint(error) {
  const reason = error && error.name === 'AbortError' ? '请求超时' : error && error.message ? error.message : String(error)
  return `无法连接 DSH (${endpoint()})：${reason}。请确认 dsh web 正在运行、端口与 dshSel.endpoint 一致，且 dsh-vscode-sel 插件已安装。`
}

async function sendSelection() {
  const log = createLogger(outputChannel())
  const editor = vscode.window.activeTextEditor
  if (!editor) {
    log.warn('没有活动编辑器')
    vscode.window.showWarningMessage('请先打开一个编辑器并选中代码。')
    return
  }
  const selection = editor.selection
  if (selection.isEmpty) {
    log.warn(`选区为空：${editor.document.uri.fsPath}`)
    vscode.window.showWarningMessage('请先选中代码片段。')
    return
  }
  const document = editor.document
  const payload = {
    filePath: pathFor(document),
    startLine: selection.start.line + 1,
    endLine: selection.end.line + 1
  }
  log.info(`推送 ${payload.filePath}:${payload.startLine}-${payload.endLine} -> ${endpoint() + PUSH_PATH}`)
  try {
    const response = await push(payload)
    log.info(`推送成功 seq=${response && response.seq !== undefined ? response.seq : '?'}`)
    vscode.window.showInformationMessage(`已发送 ${payload.filePath}${lineSuffix(selection)}，切换到 DSH 窗口即可插入。`)
  } catch (error) {
    log.error(failureHint(error))
    vscode.window.showErrorMessage(failureHint(error))
  }
}

function outputChannel() {
  if (logChannel === null) {
    logChannel = vscode.window.createOutputChannel('DSH Selection Bridge')
  }
  return logChannel
}

function createLogger(channel) {
  const stamp = () => new Date().toTimeString().slice(0, 8)
  const write = (level, message) => {
    const line = `[${stamp()}] [${level}] ${message}`
    channel.appendLine(line)
    if (process.env.DSH_SEL_DEBUG === '1') console.log(line)
  }
  return {
    info: (message) => write('INFO', message),
    warn: (message) => write('WARN', message),
    error: (message) => write('ERROR', message)
  }
}

function branchFacts() {
  const api = vscode.extensions.getExtension('vscode.git')?.exports?.getAPI(1)
  const repositories = (api && api.repositories) || []
  const roots = workspaceCandidates()
  const lines = [`工作区文件夹 ${roots.length} 个，git 扩展仓库 ${repositories.length} 个`]
  if (roots.length === 0) lines.push(`  (无工作区文件夹，活动编辑器：${vscode.window.activeTextEditor ? vscode.window.activeTextEditor.document.uri.fsPath : '无'})`)
  for (const folder of roots) {
    const branch = branchAt(folder)
    lines.push(`  文件夹 ${folder} -> git:${branch || '(空)'}`)
  }
  for (const repository of repositories) {
    const head = repository.state && repository.state.HEAD
    const label = head ? head.name || String(head.commit || '').slice(0, 8) || '(空)' : '(无 HEAD)'
    lines.push(`  仓库 ${repositoryRoot(repository)} -> ${label}`)
  }
  return lines
}

async function checkEndpoint() {
  const log = createLogger(outputChannel())
  const url = endpoint() + PENDING_PATH
  log.info(`检查端点 ${url}`)
  try {
    const response = await fetch(url, { method: 'GET' })
    if (!response.ok) {
      log.error(`端点可达但返回 HTTP ${response.status} (${url})`)
      vscode.window.showErrorMessage(`DSH 端点可达但返回 HTTP ${response.status} (${url})。`)
      return
    }
    const payload = await response.json().catch(() => ({}))
    const count = Array.isArray(payload.items) ? payload.items.length : 0
    log.info(`端点正常，当前有 ${count} 条待取`)
    vscode.window.showInformationMessage(`DSH 端点正常 (${url})，当前有 ${count} 条待取。`)
  } catch (error) {
    log.error(failureHint(error))
    vscode.window.showErrorMessage(failureHint(error))
  }
}

function git(cwd, ...args) {
  return execFileSync('git', ['-C', cwd, ...args], {
    encoding: 'utf8',
    timeout: 10000,
    windowsHide: true,
    stdio: ['ignore', 'pipe', 'ignore']
  }).trim()
}

function firstExistingDirectory(candidates) {
  for (const candidate of candidates) {
    if (candidate && typeof candidate === 'string') {
      try {
        if (fs.statSync(candidate).isDirectory()) return candidate
      } catch {
        continue
      }
    }
  }
  return null
}

function branchAt(directory) {
  let branch = ''
  try {
    branch = git(directory, 'rev-parse', '--abbrev-ref', 'HEAD')
  } catch {
    return ''
  }
  if (!branch || branch === 'HEAD') {
    try {
      return git(directory, 'rev-parse', '--short', 'HEAD')
    } catch {
      return ''
    }
  }
  return branch
}

function normalizePathEntry(value) {
  if (!value || typeof value !== 'string') return ''
  const resolved = path.resolve(value)
  return resolved === path.parse(resolved).root ? resolved : resolved.replace(/[\\/]+$/, '')
}

function isWithin(root, candidate) {
  if (!candidate) return false
  if (candidate === root) return true
  const prefix = root + path.sep
  return candidate.slice(0, prefix.length).toLowerCase() === prefix.toLowerCase()
}

function repositoryRoot(repository) {
  return normalizePathEntry(repository && repository.rootUri ? repository.rootUri.fsPath : '')
}

function workspaceCandidates() {
  const folders = []
  const list = vscode.workspace.workspaceFolders
  if (Array.isArray(list)) {
    for (const folder of list) {
      const entry = normalizePathEntry(folder && folder.uri ? folder.uri.fsPath : '')
      if (entry !== '') folders.push(entry)
    }
  }
  const active = vscode.window.activeTextEditor
  if (folders.length === 0 && active && active.document && active.document.uri) {
    const entry = normalizePathEntry(path.dirname(active.document.uri.fsPath))
    if (entry !== '') folders.push(entry)
  }
  return folders
}

function preferredRepositoryRoot() {
  const candidates = []
  const active = vscode.window.activeTextEditor
  if (active) candidates.push(normalizePathEntry(path.dirname(active.document.uri.fsPath)))
  for (const folder of workspaceCandidates()) candidates.push(folder)
  const repositories = vscode.extensions.getExtension('vscode.git')?.exports?.getAPI(1)?.repositories ?? []
  let best = null
  for (const candidate of candidates) {
    for (const repository of repositories) {
      const root = repositoryRoot(repository)
      if (root === '' || !isWithin(root, candidate)) continue
      if (best === null || root.length > best.length) best = root
    }
    if (best !== null) return best
  }
  return ''
}

function workingDirectory() {
  const preferred = preferredRepositoryRoot()
  if (preferred !== '') return preferred
  return firstExistingDirectory(workspaceCandidates())
}

function gitConfigBranch(directory) {
  try {
    return git(directory, 'config', '--get', 'branch.head')
  } catch {
    return ''
  }
}

function hasActiveFolder() {
  const roots = workspaceCandidates()
  return roots.length === 0 ? '无工作区' : '工作区:' + roots.length
}

function fallbackBranch() {
  const directory = workingDirectory()
  if (!directory) return ''
  return branchAt(directory)
}

const BRANCH_SOURCE_GIT_COMMAND = 'git-command'
const BRANCH_SOURCE_GIT_EXTENSION = 'git-extension'

function branchSource() {
  const raw = String(config().get('branchSource') || '').trim()
  return raw === BRANCH_SOURCE_GIT_EXTENSION ? BRANCH_SOURCE_GIT_EXTENSION : BRANCH_SOURCE_GIT_COMMAND
}

function parentsOf(directory) {
  const parents = []
  let current = directory
  for (;;) {
    const parent = path.dirname(current)
    if (!parent || parent === current) return parents
    parents.push(parent)
    current = parent
  }
}

function extensionBranch() {
  const nameOf = (head) => {
    if (!head) return ''
    if (head.name) return String(head.name)
    if (head.commit) return String(head.commit).slice(0, 8)
    return ''
  }
  const repositories = vscode.extensions.getExtension('vscode.git')?.exports?.getAPI(1)?.repositories ?? []
  const directory = workingDirectory()
  if (directory !== '') {
    for (const candidate of [directory, ...parentsOf(directory)]) {
      for (const repository of repositories) {
        if (repositoryRoot(repository) !== candidate) continue
        const name = nameOf(repository.state && repository.state.HEAD)
        if (name !== '') return name
      }
    }
  }
  for (const repository of repositories) {
    const name = nameOf(repository.state && repository.state.HEAD)
    if (name !== '') return name
  }
  return ''
}

let branchCache = { value: '', at: 0 }
let gitWatcher = null
let gitRepositoryWatcher = null
let gitStatusWatcher = null

async function currentBranch() {
  return resolveBranchName()
}

function invalidateBranchCache() {
  branchCache.at = 0
}

function watchRepository(repository) {
  if (repository.__dshSelWatching === true) return
  repository.__dshSelWatching = true
  if (repository.state && typeof repository.state.onDidChange === 'function') {
    repository.state.onDidChange(invalidateBranchCache)
  }
}

function watchGit() {
  const api = vscode.extensions.getExtension('vscode.git')?.exports
  if (!api) return
  for (const repository of api.repositories ?? []) watchRepository(repository)
  if (typeof api.onDidOpenRepository === 'function') {
    gitRepositoryWatcher = api.onDidOpenRepository(watchRepository)
  }
  if (typeof api.onDidChangeState === 'function') gitStatusWatcher = api.onDidChangeState(invalidateBranchCache)
}

function resolveBranchName() {
  return explainBranch().chosen
}

function explainBranch() {
  const directory = workingDirectory()
  const fromGit = directory === '' ? '' : branchAt(directory)
  const fromExtension = extensionBranch()
  const chosen = fromGit !== '' ? fromGit : fromExtension !== '' ? fromExtension : '${workspaceFolder}'
  return { directory, fromGit, fromExtension, chosen }
}

async function getBranchName() {
  const log = createLogger(outputChannel())
  const facts = explainBranch()
  log.info(`getBranchName -> ${facts.chosen}`)
  log.info(`  目录=${facts.directory || '(空)'} git=${facts.fromGit || '(空)'} git扩展=${facts.fromExtension || '(空)'}`)
  for (const line of branchFacts()) log.info(line)
  return facts.chosen
}

function showLogOutput() {
  const log = createLogger(outputChannel())
  log.info('--- 打开输出面板时的分支快照 ---')
  for (const line of branchFacts()) log.info(line)
  const facts = explainBranch()
  log.info(`最终取值 -> ${facts.chosen}`)
  outputChannel().show(true)
}

function inspectBranch() {
  const log = createLogger(outputChannel())
  const lines = [`DSH 分支诊断 v4 | DSH:${hasActiveFolder()} git扩展仓库:${((vscode.extensions.getExtension('vscode.git')?.exports?.getAPI(1)?.repositories) || []).length}`]
  for (const line of branchFacts()) lines.push(line)
  const facts = explainBranch()
  lines.push(`目录 ${facts.directory || '(空)'} -> git:${facts.fromGit || '(空)'} 扩展:${facts.fromExtension || '(空)'} 取值:${facts.chosen}`)
  for (const line of lines) log.info(line)
  vscode.window.showInformationMessage(lines.join('\n'), { modal: true })
}

function activate(context) {
  context.subscriptions.push(vscode.commands.registerCommand('dshSel.sendSelection', sendSelection))
  context.subscriptions.push(vscode.commands.registerCommand('dshSel.checkEndpoint', checkEndpoint))
  context.subscriptions.push(
    vscode.commands.registerCommand('dshSel.getBranchName', getBranchName),
    vscode.commands.registerCommand('dshSel.inspectBranch', inspectBranch),
    vscode.commands.registerCommand('dshSel.showLog', showLogOutput)
  )
  context.subscriptions.push({
    dispose: () => {
      if (gitRepositoryWatcher) gitRepositoryWatcher.dispose()
      if (gitStatusWatcher) gitStatusWatcher.dispose()
    }
  })
  context.subscriptions.push({ dispose: () => logChannel && logChannel.dispose() })
  watchGit()
  createLogger(outputChannel()).info(`扩展已激活 v4 | ${vscode.env.appName} ${vscode.version}`)
}

function deactivate() {
  if (logChannel) {
    logChannel.dispose()
    logChannel = null
  }
}

module.exports = { activate, deactivate }
