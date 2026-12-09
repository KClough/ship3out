import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const [translator, name, input] = process.argv.slice(2);
const { translate } = await import(pathToFileURL(resolve(translator)));
const code = Buffer.from(translate({ from: 'spirv', to: 'wgsl', source: readFileSync(input) }));
process.stdout.write(`static const unsigned char ${name}[] = {\n`);
for (let i = 0; i < code.length; i += 16) process.stdout.write(`    ${code.subarray(i, i + 16).join(', ')},\n`);
process.stdout.write('};\n');
