project('thorvg-fxdemo', 'cpp', version : '0.1', default_options : ['cpp_std=c++17', 'optimization=3', 'buildtype=release', 'strip=true'])

toolkit_dep = dependency('thorvg-toolkit')
configure_file(input : 'PublicSans-Regular.ttf', output : 'PublicSans-Regular.ttf', copy : true)

executable('fireworks', 'src/fireworks.cpp', dependencies : toolkit_dep)

executable('vangogh', 'src/vangogh.cpp', dependencies : toolkit_dep)

executable('waterpot', 'src/waterpot.cpp', dependencies : toolkit_dep)

executable('dust', 'src/dust.cpp', dependencies : toolkit_dep)

executable('fire', 'src/fire.cpp', dependencies : toolkit_dep)

executable('lightning', 'src/lightning.cpp', dependencies : toolkit_dep)

executable('neonsign', 'src/neonsign.cpp', dependencies : toolkit_dep)

executable('explosion', 'src/explosion.cpp', dependencies : toolkit_dep)

executable('light', 'src/light.cpp', dependencies : toolkit_dep)

executable('hair', 'src/hair.cpp', dependencies : toolkit_dep)

executable('painting', 'src/painting.cpp', dependencies : toolkit_dep)

executable('deformation', 'src/deformation.cpp', dependencies : toolkit_dep)
