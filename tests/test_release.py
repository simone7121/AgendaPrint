import zipfile
import pytest
from tools.prepare_release import export_source


def test_public_archive_excludes_private_files_and_history(tmp_path):
    files={"README.md":"Public project", "LICENSE":"License", ".git/config":"private remote",
        "Secrets/client_secret.json":"private credential", "firmware/src/printer_config.local.h":"private device",
        "artifacts/flash.bin":"private dump", "AGENTS.md":"internal instructions"}
    for name,value in files.items():
        p=tmp_path/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(value)
    output=tmp_path/"dist/source.zip"
    count=export_source(tmp_path,files,output)
    assert count==2
    with zipfile.ZipFile(output) as archive:
        assert set(archive.namelist())=={"AgendaPrint/README.md","AgendaPrint/LICENSE"}


def test_public_archive_rejects_credential_content(tmp_path):
    (tmp_path/"README.md").write_text("Accidental credential GOCSPX-"+"A"*30)
    with pytest.raises(ValueError,match="README.md"):
        export_source(tmp_path,["README.md"],tmp_path/"dist/source.zip")
    assert not (tmp_path/"dist/source.zip").exists()


def test_public_archive_rejects_paths_outside_project(tmp_path):
    with pytest.raises(ValueError,match="Percorso"):
        export_source(tmp_path,["../outside.txt"],tmp_path/"dist/source.zip")
