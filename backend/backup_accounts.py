"""Create a consistent Comunidad Obesa database copy for a new host."""

import argparse
from contextlib import closing
from pathlib import Path
import sqlite3


def backup_accounts(source: Path, destination: Path) -> None:
    with closing(sqlite3.connect(source.resolve(strict=True).as_uri() + '?mode=ro', uri=True)) as original:
        columns = {row[1] for row in original.execute('PRAGMA table_info(players)')}
        if not {'name', 'profile', 'revision'} <= columns:
            raise ValueError('El archivo de origen no es una base de Comunidad Obesa.')

        # Reserve the destination exclusively, even if two backups start at once.
        destination.touch(exist_ok=False)
        try:
            with closing(sqlite3.connect(destination)) as copy:
                original.backup(copy)
                with copy:
                    copy.execute('DELETE FROM sessions')
                if copy.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
                    raise ValueError('La copia no pasó la comprobación de integridad.')
        except (sqlite3.Error, OSError, ValueError, KeyboardInterrupt):
            destination.unlink()
            raise


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='Base actual indicada por ACCOUNT_DB')
    parser.add_argument('destination', type=Path, help='Archivo nuevo para el próximo anfitrión')
    args = parser.parse_args()
    try:
        backup_accounts(args.source, args.destination)
    except (sqlite3.Error, OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')
    print(f'Copia lista en {args.destination}. Los jugadores deben volver a iniciar sesión.')
