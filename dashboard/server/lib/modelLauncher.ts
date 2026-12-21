// Author: Max Stoddard
import { spawnSync } from 'node:child_process';
import type { ChildProcessWithoutNullStreams, SpawnOptionsWithoutStdio } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import crossSpawn from 'cross-spawn';

export type ModelLauncherMode = 'maven' | 'packaged' | 'cpp';

/** Which model the dashboard runs locally: the Java model (default) or its C++ port in cpp/. */
export type ModelBackend = 'java' | 'cpp';

export interface ModelLaunchRequest {
  repoRoot: string;
  configPath: string;
  outputPath: string;
  javaOptions?: string[];
}

export interface ModelLauncherCommand {
  command: string;
  args: string[];
  options: SpawnOptionsWithoutStdio;
  commandTemplate: string;
}

export interface ModelLauncherMetadata {
  mode: ModelLauncherMode;
  commandTemplate: string;
  mavenBin?: string;
  javaExe?: string;
  modelJar?: string;
  cppModelBin?: string;
}

export interface ModelLauncher {
  mode: ModelLauncherMode;
  metadata: ModelLauncherMetadata;
  prepare?: (request: Pick<ModelLaunchRequest, 'repoRoot'>) => void;
  buildCommand: (request: ModelLaunchRequest) => ModelLauncherCommand;
  launch: (request: ModelLaunchRequest) => ChildProcessWithoutNullStreams;
}

export interface PreparedMavenRuntime {
  javaExe: string;
  classpath: string;
}

function defaultMavenWrapperBin(repoRoot?: string): string {
  const wrapperName = process.platform === 'win32' ? 'mvnw.cmd' : 'mvnw';
  return repoRoot ? path.join(repoRoot, wrapperName) : `.${path.sep}${wrapperName}`;
}

export function getConfiguredMavenBin(repoRoot?: string): string {
  return process.env.DASHBOARD_MAVEN_BIN?.trim() || defaultMavenWrapperBin(repoRoot);
}

export function getConfiguredJavaBin(): string {
  return process.env.DASHBOARD_JAVA_BIN?.trim() || process.env.DASHBOARD_PACKAGED_JAVA_EXE?.trim() || 'java';
}

export function spawnCommand(
  command: string,
  args: string[],
  options: SpawnOptionsWithoutStdio
): ChildProcessWithoutNullStreams {
  return crossSpawn(command, args, { ...options, shell: false }) as ChildProcessWithoutNullStreams;
}

function shouldUseShellForCommand(command: string): boolean {
  return process.platform === 'win32' && /\.(?:cmd|bat)$/i.test(command);
}

function runCheckedPreparationCommand(command: string, args: string[], cwd: string, description: string): string {
  const result = spawnSync(command, args, {
    cwd,
    encoding: 'utf-8',
    shell: shouldUseShellForCommand(command)
  });
  const stdout = result.stdout ?? '';
  const stderr = result.stderr ?? '';
  const combinedOutput = `${stdout}\n${stderr}`.trim();
  if (result.error) {
    throw new Error(`Failed to ${description}: ${result.error.message}`);
  }
  if (result.status !== 0) {
    const tail = combinedOutput ? `\n${combinedOutput.slice(-4_000)}` : '';
    throw new Error(`Failed to ${description}: ${command} ${args.join(' ')} exited with status ${result.status ?? 'unknown'}.${tail}`);
  }
  return stdout.trim();
}

function parseClasspathOutput(output: string): string {
  const classpath = output
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter(Boolean)
    .filter(
      (line) =>
        line.includes(path.delimiter) ||
        /(?:^|[/\\])target[/\\]classes(?:$|[:;])/.test(line) ||
        /\.jar(?:$|[:;])/.test(line)
    )
    .at(-1);
  if (!classpath) {
    throw new Error('Failed to resolve Maven runtime classpath: Maven did not print a recognizable classpath.');
  }
  return classpath;
}

export function normalizeMavenRuntimeClasspath(repoRoot: string, classpath: string): string {
  const projectClassesDir = path.join(repoRoot, 'target', 'classes');
  const modelClassPath = path.join(projectClassesDir, 'housing', 'Model.class');
  if (!fs.existsSync(modelClassPath)) {
    throw new Error(`Maven compile did not produce the model entrypoint class: ${modelClassPath}`);
  }

  const normalizedProjectClassesDir = path.resolve(projectClassesDir);
  const entries = classpath
    .split(path.delimiter)
    .map((entry) => entry.trim())
    .filter(Boolean)
    .filter((entry) => path.resolve(repoRoot, entry) !== normalizedProjectClassesDir);

  return [projectClassesDir, ...entries].join(path.delimiter);
}

export function buildMavenModelLaunchCommand(
  mavenBin: string,
  request: ModelLaunchRequest,
  preparedRuntime?: PreparedMavenRuntime
): ModelLauncherCommand {
  const javaExe = preparedRuntime?.javaExe ?? getConfiguredJavaBin();
  const classpath = preparedRuntime?.classpath ?? '<prepared-classpath>';
  const javaOptions = request.javaOptions ?? [];

  return {
    command: javaExe,
    args: [...javaOptions, '-cp', classpath, 'housing.Model', '-configFile', request.configPath, '-outputFolder', request.outputPath, '-dev'],
    options: {
      cwd: request.repoRoot,
      shell: false
    },
    commandTemplate: `${mavenBin} -q -DskipTests compile && ${javaExe} ${javaOptions.join(' ')} -cp <prepared-classpath> housing.Model -configFile <path> -outputFolder <path> -dev`
      .replace(/\s+/g, ' ')
      .trim()
  };
}

export function buildPackagedModelLaunchCommand(
  javaExe: string,
  modelJar: string,
  request: ModelLaunchRequest
): ModelLauncherCommand {
  const javaOptions = request.javaOptions ?? [];

  return {
    command: javaExe,
    args: [...javaOptions, '-jar', modelJar, '-configFile', request.configPath, '-outputFolder', request.outputPath, '-dev'],
    options: {
      cwd: request.repoRoot,
      shell: false
    },
    commandTemplate: `${javaExe} ${javaOptions.join(' ')} -jar <modelJar> -configFile <path> -outputFolder <path> -dev`
      .replace(/\s+/g, ' ')
      .trim()
  };
}

export function createMavenModelLauncher(mavenBin = getConfiguredMavenBin(), javaExe = getConfiguredJavaBin()): ModelLauncher {
  const preparedByRepoRoot = new Map<string, PreparedMavenRuntime>();
  const metadata: ModelLauncherMetadata = {
    mode: 'maven',
    mavenBin,
    javaExe,
    commandTemplate: `${mavenBin} -q -DskipTests compile && ${javaExe} -cp <prepared-classpath> housing.Model -configFile <path> -outputFolder <path> -dev`
  };

  const prepare = (request: Pick<ModelLaunchRequest, 'repoRoot'>): PreparedMavenRuntime => {
    const repoRoot = path.resolve(request.repoRoot);
    const cached = preparedByRepoRoot.get(repoRoot);
    if (cached) {
      return cached;
    }

    runCheckedPreparationCommand(mavenBin, ['-q', '-DskipTests', 'compile'], repoRoot, 'compile the model for dashboard execution');
    const classpathOutput = runCheckedPreparationCommand(
      mavenBin,
      ['-q', '-Dexec.classpathScope=runtime', '-Dexec.executable=echo', '-Dexec.args=%classpath', 'exec:exec'],
      repoRoot,
      'resolve the model runtime classpath'
    );
    const preparedRuntime = {
      javaExe,
      classpath: normalizeMavenRuntimeClasspath(repoRoot, parseClasspathOutput(classpathOutput))
    };
    preparedByRepoRoot.set(repoRoot, preparedRuntime);
    return preparedRuntime;
  };

  return {
    mode: 'maven',
    metadata,
    prepare: (request) => {
      prepare(request);
    },
    buildCommand: (request) =>
      buildMavenModelLaunchCommand(
        mavenBin,
        request,
        preparedByRepoRoot.get(path.resolve(request.repoRoot)) ?? { javaExe, classpath: '<prepared-classpath>' }
      ),
    launch: (request) => {
      const command = buildMavenModelLaunchCommand(mavenBin, request, prepare(request));
      return spawnCommand(command.command, command.args, command.options);
    }
  };
}

export function createPackagedModelLauncher(javaExe: string, modelJar: string): ModelLauncher {
  const metadata: ModelLauncherMetadata = {
    mode: 'packaged',
    javaExe,
    modelJar,
    commandTemplate: `${javaExe} -jar <modelJar> -configFile <path> -outputFolder <path> -dev`
  };

  return {
    mode: 'packaged',
    metadata,
    buildCommand: (request) => buildPackagedModelLaunchCommand(javaExe, modelJar, request),
    launch: (request) => {
      const command = buildPackagedModelLaunchCommand(javaExe, modelJar, request);
      return spawnCommand(command.command, command.args, command.options);
    }
  };
}

const MODEL_BACKEND_ENV = 'DASHBOARD_MODEL_BACKEND';
const CPP_MODEL_BIN_ENV = 'DASHBOARD_CPP_MODEL_BIN';
const CMAKE_BIN_ENV = 'DASHBOARD_CMAKE_BIN';
const CPP_BUILD_PRESET = 'release';
const CPP_MODEL_TARGET = 'housing-model';

/**
 * Reads DASHBOARD_MODEL_BACKEND: unset or "java" runs the Java model, "cpp" the C++ port.
 * Any other value is an error, so a typo cannot silently run the wrong model.
 */
export function getConfiguredModelBackend(): ModelBackend {
  const raw = process.env[MODEL_BACKEND_ENV]?.trim().toLowerCase() ?? '';
  if (raw === '' || raw === 'java') {
    return 'java';
  }
  if (raw === 'cpp') {
    return 'cpp';
  }
  throw new Error(`${MODEL_BACKEND_ENV} must be "java" or "cpp", not "${process.env[MODEL_BACKEND_ENV]}".`);
}

/** The prebuilt C++ model set by DASHBOARD_CPP_MODEL_BIN, or null to build it from cpp/ in the repository. */
export function getConfiguredCppModelBin(): string | null {
  return process.env[CPP_MODEL_BIN_ENV]?.trim() || null;
}

export function getConfiguredCmakeBin(): string {
  return process.env[CMAKE_BIN_ENV]?.trim() || 'cmake';
}

/** Where the release preset of cpp/CMakePresets.json puts the model executable. */
export function defaultCppModelBin(repoRoot: string): string {
  const executable = process.platform === 'win32' ? `${CPP_MODEL_TARGET}.exe` : CPP_MODEL_TARGET;
  return path.join(repoRoot, 'cpp', 'build', CPP_BUILD_PRESET, executable);
}

/**
 * The C++ model takes the same arguments as the Java model. JVM options have no meaning for it,
 * so a request that carries any is refused rather than silently run without them.
 */
export function buildCppModelLaunchCommand(modelBin: string, request: ModelLaunchRequest): ModelLauncherCommand {
  if (request.javaOptions && request.javaOptions.length > 0) {
    throw new Error(`JVM options do not apply to the C++ model: ${request.javaOptions.join(' ')}`);
  }
  return {
    command: modelBin,
    args: ['-configFile', request.configPath, '-outputFolder', request.outputPath, '-dev'],
    options: {
      cwd: request.repoRoot,
      shell: false
    },
    commandTemplate: `${modelBin} -configFile <path> -outputFolder <path> -dev`
  };
}

/**
 * Launches the C++ model. With a prebuilt binary (DASHBOARD_CPP_MODEL_BIN or the modelBin argument)
 * prepare only checks that it exists. Otherwise prepare configures (first time only) and builds the
 * release preset in <repoRoot>/cpp, as the Maven launcher compiles the Java model; the build is
 * incremental, so it is quick when nothing changed.
 */
export function createCppModelLauncher(
  modelBin: string | null = getConfiguredCppModelBin(),
  cmakeBin = getConfiguredCmakeBin()
): ModelLauncher {
  const preparedByRepoRoot = new Map<string, string>();
  const buildCommandTemplate = `${cmakeBin} --build --preset ${CPP_BUILD_PRESET} --target ${CPP_MODEL_TARGET}`;
  const metadata: ModelLauncherMetadata = {
    mode: 'cpp',
    ...(modelBin ? { cppModelBin: modelBin } : {}),
    commandTemplate: modelBin
      ? `${modelBin} -configFile <path> -outputFolder <path> -dev`
      : `${buildCommandTemplate} && cpp/build/${CPP_BUILD_PRESET}/${CPP_MODEL_TARGET} -configFile <path> -outputFolder <path> -dev`
  };

  const resolveBin = (repoRoot: string): string => modelBin ?? defaultCppModelBin(repoRoot);

  const prepare = (request: Pick<ModelLaunchRequest, 'repoRoot'>): string => {
    const repoRoot = path.resolve(request.repoRoot);
    const cached = preparedByRepoRoot.get(repoRoot);
    if (cached) {
      return cached;
    }

    const bin = resolveBin(repoRoot);
    if (!modelBin) {
      const cppRoot = path.join(repoRoot, 'cpp');
      const buildDir = path.join(cppRoot, 'build', CPP_BUILD_PRESET);
      if (!fs.existsSync(path.join(buildDir, 'CMakeCache.txt'))) {
        runCheckedPreparationCommand(cmakeBin, ['--preset', CPP_BUILD_PRESET], cppRoot, 'configure the C++ model build');
      }
      runCheckedPreparationCommand(
        cmakeBin,
        ['--build', '--preset', CPP_BUILD_PRESET, '--target', CPP_MODEL_TARGET],
        cppRoot,
        'build the C++ model for dashboard execution'
      );
    }
    if (!fs.existsSync(bin)) {
      throw new Error(`C++ model executable not found: ${bin}`);
    }
    preparedByRepoRoot.set(repoRoot, bin);
    metadata.cppModelBin = bin;
    return bin;
  };

  return {
    mode: 'cpp',
    metadata,
    prepare: (request) => {
      prepare(request);
    },
    buildCommand: (request) =>
      buildCppModelLaunchCommand(preparedByRepoRoot.get(path.resolve(request.repoRoot)) ?? resolveBin(request.repoRoot), request),
    launch: (request) => {
      const command = buildCppModelLaunchCommand(prepare(request), request);
      return spawnCommand(command.command, command.args, command.options);
    }
  };
}

/** The launcher for local runs, chosen by DASHBOARD_MODEL_BACKEND. */
export function createDefaultModelLauncher(): ModelLauncher {
  return getConfiguredModelBackend() === 'cpp' ? createCppModelLauncher() : createMavenModelLauncher();
}
