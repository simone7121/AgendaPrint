"""Export current tracked sources without private files or development history."""
from pathlib import Path,PurePosixPath
import fnmatch
import re
import subprocess
import zipfile

PRIVATE_PARTS={'.git','.venv','.pio','.pio-home','secrets','artifacts','logs','dist',
               '__pycache__','.pytest_cache','managed_components','superpowers'}
PRIVATE_NAMES=('*.local.*','client_secret*.json','credentials*.json','*token*.json',
               '*.bin','*.elf','*.map','*.log','*.dmp')
CREDENTIALS=[
    re.compile(rb'GOCSPX-[A-Za-z0-9_-]{20,}'),
    re.compile(rb'ya29\.[A-Za-z0-9_-]{20,}'),
    re.compile(rb'1//[A-Za-z0-9_-]{20,}'),
    re.compile(rb'-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----'),
    re.compile(rb'\b[0-9]{10,}-[a-z0-9_-]+\.apps\.googleusercontent\.com'),
]


def private_path(path):
    p=PurePosixPath(path)
    return (bool(set(part.lower() for part in p.parts)&PRIVATE_PARTS)
            or p.name=='AGENTS.md'
            or any(fnmatch.fnmatch(p.name.lower(),pattern) for pattern in PRIVATE_NAMES))


def export_source(root,paths,output):
    root=Path(root).resolve();entries=[]
    for name in sorted(paths):
        relative=PurePosixPath(name)
        if relative.is_absolute() or '..' in relative.parts or '\\' in name:
            raise ValueError('Percorso non valido nel progetto')
        if private_path(name):
            continue
        source=root.joinpath(*relative.parts)
        if source.is_symlink() or not source.resolve().is_relative_to(root):
            raise ValueError('Percorso esterno o collegamento simbolico: '+name)
        if not source.is_file():
            raise ValueError('File versionato mancante: '+name)
        content=source.read_bytes()
        if any(pattern.search(content) for pattern in CREDENTIALS):
            raise ValueError('Possibile credenziale nel file: '+name)
        entries.append((name,content))
    output=Path(output);output.parent.mkdir(parents=True,exist_ok=True)
    temporary=output.with_suffix('.zip.tmp')
    try:
        with zipfile.ZipFile(temporary,'w',zipfile.ZIP_DEFLATED) as archive:
            for name,content in entries:
                archive.writestr('AgendaPrint/'+name,content)
        temporary.replace(output)
    finally:
        if temporary.exists():temporary.unlink()
    return len(entries)


def main():
    root=Path(__file__).resolve().parents[1]
    result=subprocess.run(['git','ls-files','-z'],cwd=root,check=True,capture_output=True)
    paths=[name.decode('utf-8') for name in result.stdout.split(b'\0') if name]
    output=root/'dist/AgendaPrint-source.zip'
    count=export_source(root,paths,output)
    print(f'Archivio pubblico: {output}\nFile inclusi: {count}. Cronologia e configurazioni private escluse.')


if __name__=='__main__':
    main()
