// Referência para um host Node local. Este arquivo nunca entra no bundle web.
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';

export async function openNativeBridge(executable, mode = '--null', cwd) {
  // Só para testes: em --offline o áudio anda por pedidos "render"; --serve
  // é o plugin CLAP dentro do host mínimo (test_clap_plugin).
  if (!['--null', '--duplex', '--offline', '--serve'].includes(mode)) throw new Error('Modo de áudio inválido.');
  const child = spawn(executable, [mode], { cwd, stdio: ['pipe', 'pipe', 'inherit'] });
  const lines = createInterface({ input: child.stdout });
  const pending = [];
  let closed = false;
  const finish = (cause) => {
    closed = true;
    for (const request of pending.splice(0)) {
      clearTimeout(request.timeout);
      request.reject(cause);
    }
  };
  const exited = new Promise((resolve) => child.once('close', () => {
    finish(new Error('Processo de áudio encerrado.'));
    resolve();
  }));
  // Um processo que não sai com SIGTERM recebe SIGKILL: nada fica esperando
  // para sempre por um motor travado.
  const kill = () => {
    child.kill();
    setTimeout(() => child.kill('SIGKILL'), 2000).unref();
  };
  const abort = (error) => {
    finish(error);
    kill();
  };
  child.on('error', finish);
  child.stdin.on('error', abort);
  lines.on('line', (line) => {
    const request = pending.shift();
    if (!request) return;
    clearTimeout(request.timeout);
    try {
      const reply = JSON.parse(line);
      if (reply.error) request.reject(new Error(reply.error));
      else request.resolve(reply.result);
    } catch (error) {
      request.reject(error);
      abort(error);
    }
  });
  return {
    request(command) {
      return new Promise((resolve, reject) => {
        if (closed) return reject(new Error('Conexão de áudio encerrada.'));
        const line = JSON.stringify(command);
        const timeout = setTimeout(() => abort(new Error('Motor nativo sem resposta.')), 30000);
        pending.push({ resolve, reject, timeout });
        child.stdin.write(line + '\n');
      });
    },
    async close() {
      if (!closed) {
        closed = true;
        child.stdin.end();
      }
      const timer = setTimeout(kill, 5000);
      await exited;
      clearTimeout(timer);
    },
  };
}
