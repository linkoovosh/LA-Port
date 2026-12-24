"""Read only the six decoded reference resources used by the FR1 fitter."""
import hashlib
from . import bodyfit, writer

REFERENCES = {
    'feet_fr1_000_nude_cull+hi': (3664, 'A162728836A34CDABC1CC82E371125087028597037D974089068D4FB1B3E7098'),
    'hand_fr1_000_nude_cull+hi': (4192, '9D662777B702116BC210DE75C93999F591DCD4EBAF1FC1574A0FD965B48A49D6'),
    'player_story000_00_head_fr1_lat_000_m+hi': (2432, 'F73440D0C7A2900FF606C97B40CDA2D940ADF43975A384F54E92FF833E5CA3C7'),
    'giletlifevest_mr1_000_regular_c_full_ws20': (4256, 'B13A75E3C0DAB421182D6FF563396C638A6D4814FFA5147DF5F1E0E3F5029050'),
    'giletlifevest_mr1_000_regular_c_full_ws20+hi': (3056, '6EEB5E81A2A63FA52E8E672B85A22479A5C4966760E8E0A44CDEEAEC200AC1C9'),
    'giletlifevest_mr1_000_regular_c_full_ws20+lo': (2992, '6DE9FA3E86CEEBDF11A9611B76BC1F2638FB2F657096379043418BEBB1852794'),
}


def load_rig(src, sex):
    if sex != 'fr1':
        raise ValueError('This character profile requires the FR1 rig')

    def read(name):
        virtual, expected = REFERENCES[name]
        for folder in (src, src/'bodysrc-fr1'):
            path = folder/(name+'.zdd')
            if not path.is_file():
                continue
            if path.stat().st_size <= 2 << 20:
                data = path.read_bytes()
                if hashlib.sha256(data).hexdigest().upper() == expected:
                    return writer.Drawable(data, virtual, name)
            raise ValueError(f'Wrong reference version or format for {path.name}')
        raise ValueError(f'Missing decoded reference {name}.zdd')

    names = ['hand_fr1_000_nude_cull+hi', 'feet_fr1_000_nude_cull+hi',
             'player_story000_00_head_fr1_lat_000_m+hi']
    parts = [read(n) for n in names]
    body = bodyfit.Body([(n,d.geometry(0)) for n,d in zip(names,parts)])
    body.parts, body.load, body.sex = parts, read, sex
    return body
